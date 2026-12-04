#include "Project.h"

#include "MediaAsset.h"
#include "ProjectSettings.h"
#include "Version.h"
#include "models/MediaBinModel.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QSet>
#include <QUuid>

#include <algorithm>

namespace Veyra {
namespace {

QDateTime parseTimestamp(const QJsonValue &value)
{
    if (!value.isString()) {
        return {};
    }
    const QString text = value.toString();
    QDateTime parsed = QDateTime::fromString(text, Qt::ISODateWithMs);
    if (!parsed.isValid()) {
        parsed = QDateTime::fromString(text, Qt::ISODate);
    }
    return parsed;
}

QJsonObject projectExtras(const QJsonObject &project)
{
    static const QSet<QString> known = {
        QStringLiteral("id"),         QStringLiteral("name"),
        QStringLiteral("createdAt"),  QStringLiteral("modifiedAt"),
        QStringLiteral("settings"),   QStringLiteral("media"),
        QStringLiteral("timeline"),   QStringLiteral("beats"),
    };
    QJsonObject extras;
    for (auto it = project.constBegin(); it != project.constEnd(); ++it) {
        if (!known.contains(it.key())) {
            extras.insert(it.key(), it.value());
        }
    }
    return extras;
}

QJsonObject rootExtras(const QJsonObject &root)
{
    static const QSet<QString> known = {
        QStringLiteral("format"),
        QStringLiteral("version"),
        QStringLiteral("project"),
    };
    QJsonObject extras;
    for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
        if (!known.contains(it.key())) {
            extras.insert(it.key(), it.value());
        }
    }
    return extras;
}

} // namespace

Project::Project(QObject *parent)
    : QObject(parent)
    , id_(QUuid::createUuid().toString(QUuid::WithoutBraces))
    , createdAt_(QDateTime::currentDateTimeUtc())
    , modifiedAt_(createdAt_)
    , settings_(new ProjectSettings(this))
    , mediaBin_(new MediaBinModel(this))
    , timeline_(new Timeline(mediaBin_, settings_->frameRate(), this))
{
    connectModelSignals();
}

void Project::connectModelSignals()
{
    connect(settings_, &ProjectSettings::changed, this, [this] {
        touch();
        emit metadataChanged();
    });
    connect(mediaBin_, &MediaBinModel::countChanged, this, [this] {
        emit mediaCountChanged();
        touch();
    });
    connect(mediaBin_, &MediaBinModel::assetAdded, this, [this] {
        ++mediaRevision_;
        emit mediaRevisionChanged();
        emit mediaChanged();
    });
    connect(mediaBin_, &MediaBinModel::assetRemoved, this, [this] {
        ++mediaRevision_;
        emit mediaRevisionChanged();
        emit mediaChanged();
    });
    connect(mediaBin_, &MediaBinModel::assetsReset, this, [this] {
        ++mediaRevision_;
        emit mediaRevisionChanged();
        emit mediaChanged();
    });
    connect(mediaBin_, &QAbstractItemModel::dataChanged, this, [this] {
        ++mediaRevision_;
        emit mediaRevisionChanged();
        emit mediaChanged();
    });
    connect(timeline_, &Timeline::changed, this, [this] {
        emit timelineChanged();
        emit metadataChanged();
        timeline_->setFps(settings_->frameRate());
        touch();
    });
    connect(settings_, &ProjectSettings::changed, this, [this] {
        timeline_->setFps(settings_->frameRate());
        timeline_->setAudioSampleRate(settings_->audioSampleRate());
    });
    connect(timeline_, &Timeline::viewChanged, this, [this] { touch(); });
}

int Project::mediaCount() const
{
    return mediaBin_ ? mediaBin_->count() : 0;
}

QJsonObject Project::timeline() const
{
    return timeline_->toJson();
}

bool Project::hasTimelineContent() const
{
    return timeline_->clipCount() > 0;
}

QJsonObject Project::emptyTimeline()
{
    QJsonObject timeline;
    timeline.insert(QStringLiteral("version"), kTimelineFormatVersion);
    timeline.insert(QStringLiteral("playheadFrame"), 0);
    timeline.insert(QStringLiteral("view"),
                    QJsonObject{{QStringLiteral("pixelsPerSecond"), 80.0},
                                {QStringLiteral("scrollX"), 0.0}});
    timeline.insert(QStringLiteral("tracks"), QJsonArray());
    return timeline;
}

std::unique_ptr<Project> Project::createNew(const QString &name)
{
    auto project = std::make_unique<Project>();
    QString error;
    if (!project->setName(name, &error)) {
        project->name_ = QStringLiteral("Untitled Project");
    }
    project->createdAt_ = QDateTime::currentDateTimeUtc();
    project->modifiedAt_ = project->createdAt_;
    project->dirty_ = false;
    return project;
}

bool Project::validateName(const QString &name, QString *error)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        if (error) {
            *error = QStringLiteral("Project name cannot be empty.");
        }
        return false;
    }
    if (trimmed.size() > 120) {
        if (error) {
            *error = QStringLiteral("Project name cannot be longer than 120 characters.");
        }
        return false;
    }
    if (trimmed.contains(QLatin1Char('/')) || trimmed.contains(QLatin1Char('\\'))) {
        if (error) {
            *error = QStringLiteral("Project name cannot contain path separators.");
        }
        return false;
    }
    return true;
}

bool Project::setName(const QString &name, QString *error)
{
    if (!validateName(name, error)) {
        return false;
    }
    const QString trimmed = name.trimmed();
    if (trimmed == name_) {
        return true;
    }
    name_ = trimmed;
    emit nameChanged();
    touch();
    return true;
}

bool Project::setSettings(int width, int height, double frameRate, int audioSampleRate,
                          QString *error)
{
    const bool changed = width != settings_->width() || height != settings_->height()
                         || !qFuzzyCompare(frameRate, settings_->frameRate())
                         || audioSampleRate != settings_->audioSampleRate();
    if (!settings_->apply(width, height, frameRate, audioSampleRate, error)) {
        return false;
    }
    if (changed) {
        touch();
    }
    return true;
}

bool Project::setTimeline(const QJsonObject &timeline, QString *error)
{
    if (!timeline_->fromJson(timeline, error)) {
        return false;
    }
    emit timelineChanged();
    touch();
    return true;
}

bool Project::setBeatAnalysis(const QString &assetId, const BeatAnalysis &analysis)
{
    if (assetId.isEmpty()) {
        return false;
    }
    beats_.insert(assetId, analysis);
    emit beatsChanged();
    touch();
    return true;
}

void Project::clearBeatAnalysis(const QString &assetId)
{
    if (!beats_.remove(assetId)) {
        return;
    }
    emit beatsChanged();
    touch();
}

void Project::markDirty()
{
    if (loading_) {
        return;
    }
    if (!dirty_) {
        dirty_ = true;
        emit dirtyChanged();
    }
}

void Project::touch()
{
    if (loading_) {
        return;
    }
    modifiedAt_ = QDateTime::currentDateTimeUtc();
    emit metadataChanged();
    markDirty();
}

void Project::setClean()
{
    if (dirty_) {
        dirty_ = false;
        emit dirtyChanged();
    }
}

void Project::setModifiedNow()
{
    modifiedAt_ = QDateTime::currentDateTimeUtc();
    emit metadataChanged();
}

QJsonObject Project::toJson() const
{
    QJsonObject root = extraRootFields_;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kProjectFormat));
    root.insert(QStringLiteral("version"), kProjectFormatVersion);

    QJsonObject project = extraProjectFields_;
    project.insert(QStringLiteral("id"), id_);
    project.insert(QStringLiteral("name"), name_);
    project.insert(QStringLiteral("createdAt"), createdAt_.toUTC().toString(Qt::ISODateWithMs));
    project.insert(QStringLiteral("modifiedAt"), modifiedAt_.toUTC().toString(Qt::ISODateWithMs));
    project.insert(QStringLiteral("settings"), settings_->toJson());

    QJsonArray media;
    for (const MediaAsset &asset : mediaBin_->assets()) {
        media.append(asset.toJson());
    }
    project.insert(QStringLiteral("media"), media);
    project.insert(QStringLiteral("timeline"), timeline_->toJson());
    if (!beats_.isEmpty()) {
        QJsonObject beats;
        for (auto it = beats_.constBegin(); it != beats_.constEnd(); ++it) {
            beats.insert(it.key(), it.value().toJson());
        }
        project.insert(QStringLiteral("beats"), beats);
    }
    root.insert(QStringLiteral("project"), project);
    return root;
}

std::unique_ptr<Project> Project::fromJson(const QJsonObject &root, QString *error)
{
    auto fail = [error](const QString &message) -> std::unique_ptr<Project> {
        if (error) {
            *error = message;
        }
        return nullptr;
    };

    if (root.value(QStringLiteral("format")).toString() != QLatin1String(kProjectFormat)) {
        return fail(QStringLiteral("This file is not a Veyra project (missing or wrong format "
                                   "identifier)."));
    }

    const QJsonValue versionValue = root.value(QStringLiteral("version"));
    const int formatVersion =
        versionValue.isDouble() ? static_cast<int>(versionValue.toDouble(-1)) : -1;
    if (formatVersion < kMinSupportedProjectFormatVersion
        || formatVersion > kProjectFormatVersion) {
        if (formatVersion > kProjectFormatVersion) {
            return fail(QStringLiteral("This project was created by a newer version of Veyra "
                                       "Studio (format version %1). Update Veyra Studio to open it.")
                            .arg(formatVersion));
        }
        return fail(QStringLiteral("This project uses an unsupported format version."));
    }

    const QJsonValue projectValue = root.value(QStringLiteral("project"));
    if (!projectValue.isObject()) {
        return fail(QStringLiteral("The project document is missing its project data."));
    }
    const QJsonObject projectJson = projectValue.toObject();

    const QString id = projectJson.value(QStringLiteral("id")).toString();
    if (id.isEmpty() || QUuid::fromString(id).isNull()) {
        return fail(QStringLiteral("The project has a missing or invalid identifier."));
    }

    const QString name = projectJson.value(QStringLiteral("name")).toString();
    QString nameError;
    if (!validateName(name, &nameError)) {
        return fail(QStringLiteral("The project name is invalid: %1").arg(nameError));
    }

    const QDateTime createdAt = parseTimestamp(projectJson.value(QStringLiteral("createdAt")));
    const QDateTime modifiedAt = parseTimestamp(projectJson.value(QStringLiteral("modifiedAt")));
    if (!createdAt.isValid() || !modifiedAt.isValid()) {
        return fail(QStringLiteral("The project has missing or invalid timestamps."));
    }

    const QJsonValue settingsValue = projectJson.value(QStringLiteral("settings"));
    if (!settingsValue.isObject()) {
        return fail(QStringLiteral("The project is missing its settings."));
    }

    QJsonObject timeline;
    const QJsonValue timelineValue = projectJson.value(QStringLiteral("timeline"));
    if (!timelineValue.isUndefined()) {
        if (!timelineValue.isObject()) {
            return fail(QStringLiteral("The project timeline data is malformed."));
        }
        timeline = timelineValue.toObject();
    }

    const QJsonValue mediaValue = projectJson.value(QStringLiteral("media"));
    if (!mediaValue.isUndefined() && !mediaValue.isArray()) {
        return fail(QStringLiteral("The project media list is malformed."));
    }

    auto project = std::make_unique<Project>();
    project->loading_ = true;
    project->id_ = id;
    project->name_ = name.trimmed();
    project->createdAt_ = createdAt;
    project->modifiedAt_ = modifiedAt;

    QString settingsError;
    if (!project->settings_->applyJson(settingsValue.toObject(), &settingsError)) {
        return fail(QStringLiteral("Invalid project settings: %1").arg(settingsError));
    }

    QSet<QString> seenIds;
    const QJsonArray mediaArray = mediaValue.toArray();
    for (int i = 0; i < mediaArray.size(); ++i) {
        const QJsonValue entry = mediaArray.at(i);
        if (!entry.isObject()) {
            return fail(QStringLiteral("Media entry %1 is not an object.").arg(i + 1));
        }
        QString assetError;
        const auto asset = MediaAsset::fromJson(entry.toObject(), &assetError);
        if (!asset.has_value()) {
            return fail(QStringLiteral("Media entry %1 is invalid: %2").arg(i + 1).arg(assetError));
        }
        if (seenIds.contains(asset->id)) {
            return fail(QStringLiteral("The project references media identifier “%1” more than "
                                       "once.")
                            .arg(asset->id));
        }
        seenIds.insert(asset->id);
        if (!project->mediaBin_->addAsset(*asset, &assetError)) {
            return fail(QStringLiteral("Could not load media entry %1: %2")
                            .arg(i + 1)
                            .arg(assetError));
        }
    }

    project->timeline_->setFps(project->settings_->frameRate());
    project->timeline_->setAudioSampleRate(project->settings_->audioSampleRate());
    if (!timeline.isEmpty() && !project->timeline_->fromJson(timeline, &settingsError)) {
        return fail(QStringLiteral("Invalid timeline: %1").arg(settingsError));
    }

    const QJsonValue beatsValue = projectJson.value(QStringLiteral("beats"));
    if (beatsValue.isObject()) {
        const QJsonObject beats = beatsValue.toObject();
        for (auto it = beats.constBegin(); it != beats.constEnd(); ++it) {
            if (it.value().isObject()) {
                project->beats_.insert(it.key(), BeatAnalysis::fromJson(it.value().toObject()));
            }
        }
    }

    project->extraRootFields_ = rootExtras(root);
    project->extraProjectFields_ = projectExtras(projectJson);
    project->loading_ = false;
    project->dirty_ = false;
    project->timeline_->clearUndoHistory();
    return project;
}

} // namespace Veyra
