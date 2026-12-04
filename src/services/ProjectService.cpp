#include "ProjectService.h"

#include "core/Project.h"
#include "core/ProjectSettings.h"
#include "core/Version.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace Veyra {
namespace {

QString ensureProjectExtension(const QString &path)
{
    if (path.endsWith(QLatin1String(".veyra"), Qt::CaseInsensitive)) {
        return path;
    }
    return path + QStringLiteral(".veyra");
}

QString sanitizeFileStem(const QString &name)
{
    QString stem = name.trimmed();
    for (QChar &character : stem) {
        const ushort code = character.unicode();
        if (code < 0x20 || QStringLiteral("/\\:*?\"<>|").contains(character)) {
            character = QLatin1Char('-');
        }
    }
    while (stem.startsWith(QLatin1Char('.')) || stem.startsWith(QLatin1Char(' '))) {
        stem.remove(0, 1);
    }
    while (stem.endsWith(QLatin1Char('.')) || stem.endsWith(QLatin1Char(' '))) {
        stem.chop(1);
    }
    if (stem.isEmpty()) {
        stem = QStringLiteral("Untitled Project");
    }
    if (stem.size() > 80) {
        stem.truncate(80);
    }
    return stem;
}

} // namespace

ProjectService::ProjectService(QObject *parent)
    : QObject(parent)
    , project_(Project::createNew(QStringLiteral("Untitled Project")))
{
}

bool ProjectService::fail(const QString &message)
{
    lastError_ = message;
    return false;
}

bool ProjectService::writeProject(Project *project, const QString &filePath, QString *error) const
{
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = QStringLiteral("Could not write the project file: %1").arg(file.errorString());
        }
        return false;
    }

    QByteArray data = QJsonDocument(project->toJson()).toJson(QJsonDocument::Indented);
    data.append('\n');
    if (file.write(data) != data.size()) {
        if (error) {
            *error = QStringLiteral("Could not write the project file: %1").arg(file.errorString());
        }
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("Could not finish saving the project: %1")
                         .arg(file.errorString());
        }
        return false;
    }
    return true;
}

void ProjectService::installProject(std::unique_ptr<Project> project, const QString &filePath)
{
    const bool pathChanged = filePath_ != filePath;
    // Keep the previous document alive until every listener has switched away
    // from it. Destroying it first would leave the controller and the media
    // filter holding dangling pointers while projectChanged() is delivered.
    auto previousProject = std::move(project_);
    project_ = std::move(project);
    filePath_ = filePath;
    lastError_.clear();
    emit projectChanged();
    if (pathChanged) {
        emit filePathChanged();
    }
}

QString ProjectService::suggestFilePath(const QString &name, const QString &directory)
{
    const QString base = directory.trimmed().isEmpty() ? QDir::homePath() : directory.trimmed();
    return QDir(base).filePath(sanitizeFileStem(name) + QStringLiteral(".veyra"));
}

bool ProjectService::createNewProject(const QString &name, const QString &filePath, int width,
                                      int height, double frameRate, int audioSampleRate)
{
    QString error;
    if (!Project::validateName(name, &error)) {
        return fail(error);
    }
    if (!ProjectSettings::validateValues(width, height, frameRate, audioSampleRate, &error)) {
        return fail(error);
    }

    const QString targetPath = ensureProjectExtension(QDir::cleanPath(filePath));
    const QFileInfo targetInfo(targetPath);
    if (targetInfo.exists()) {
        return fail(QStringLiteral("A project already exists at “%1”. Choose another name or "
                                   "location.")
                        .arg(targetPath));
    }

    QDir parentDir = targetInfo.absoluteDir();
    if (!parentDir.exists() && !QDir().mkpath(parentDir.absolutePath())) {
        return fail(QStringLiteral("Could not create the project folder “%1”.")
                        .arg(parentDir.absolutePath()));
    }
    if (!QFileInfo(parentDir.absolutePath()).isWritable()) {
        return fail(QStringLiteral("The project folder “%1” is not writable.")
                        .arg(parentDir.absolutePath()));
    }

    auto candidate = Project::createNew(name);
    if (!candidate->setSettings(width, height, frameRate, audioSampleRate, &error)) {
        return fail(error);
    }
    candidate->setModifiedNow();

    if (!writeProject(candidate.get(), targetPath, &error)) {
        return fail(error);
    }
    candidate->setClean();
    installProject(std::move(candidate), targetPath);
    return true;
}

bool ProjectService::openProject(const QString &filePath)
{
    const QFileInfo info(filePath);
    if (!info.exists()) {
        return fail(QStringLiteral("The project file “%1” does not exist.").arg(filePath));
    }
    if (!info.isFile() || !info.isReadable()) {
        return fail(QStringLiteral("The project file cannot be read."));
    }
    if (info.size() > kMaxProjectFileBytes) {
        return fail(QStringLiteral("The project file is unexpectedly large and was not opened."));
    }

    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("Could not open the project file: %1").arg(file.errorString()));
    }
    const QByteArray data = file.readAll();
    if (data.isEmpty()) {
        return fail(QStringLiteral("The project file is empty."));
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return fail(QStringLiteral("The project file is not valid JSON (offset %1): %2")
                        .arg(parseError.offset)
                        .arg(parseError.errorString()));
    }
    if (!document.isObject()) {
        return fail(QStringLiteral("The project file does not contain a project document."));
    }

    QString projectError;
    auto candidate = Project::fromJson(document.object(), &projectError);
    if (!candidate) {
        return fail(projectError);
    }

    installProject(std::move(candidate), info.absoluteFilePath());
    return true;
}

bool ProjectService::saveProject()
{
    if (filePath_.isEmpty()) {
        return fail(QStringLiteral("This project has not been saved yet. Use Save As to choose a "
                                   "file location."));
    }
    return saveProjectAs(filePath_);
}

bool ProjectService::saveProjectAs(const QString &filePath)
{
    if (!project_) {
        return fail(QStringLiteral("There is no project to save."));
    }

    const QString targetPath = ensureProjectExtension(QDir::cleanPath(filePath));
    if (targetPath.isEmpty() || targetPath == QLatin1String(".veyra")) {
        return fail(QStringLiteral("Choose a valid file name for the project."));
    }

    const QFileInfo targetInfo(targetPath);
    QDir parentDir = targetInfo.absoluteDir();
    if (!parentDir.exists() && !QDir().mkpath(parentDir.absolutePath())) {
        return fail(QStringLiteral("Could not create the project folder “%1”.")
                        .arg(parentDir.absolutePath()));
    }
    if (!QFileInfo(parentDir.absolutePath()).isWritable()) {
        return fail(QStringLiteral("The project folder “%1” is not writable.")
                        .arg(parentDir.absolutePath()));
    }

    project_->setModifiedNow();
    QString error;
    if (!writeProject(project_.get(), targetPath, &error)) {
        return fail(error);
    }

    const bool pathChanged = filePath_ != targetPath;
    filePath_ = targetPath;
    project_->setClean();
    lastError_.clear();
    if (pathChanged) {
        emit filePathChanged();
    }
    emit saved(filePath_);
    return true;
}

} // namespace Veyra
