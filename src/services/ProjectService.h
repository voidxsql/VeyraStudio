#pragma once

#include <QObject>
#include <QString>

#include <memory>

namespace Veyra {

class Project;

/// Owns the current project document and all disk persistence. The service
/// swaps a fully-loaded project into place only after validation succeeds, so a
/// bad file can never damage the project that is currently open.
class ProjectService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Veyra::Project *project READ project NOTIFY projectChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY filePathChanged)

public:
    explicit ProjectService(QObject *parent = nullptr);

    [[nodiscard]] Project *project() const { return project_.get(); }
    [[nodiscard]] QString filePath() const { return filePath_; }
    [[nodiscard]] bool hasFilePath() const { return !filePath_.isEmpty(); }
    [[nodiscard]] QString lastError() const { return lastError_; }

    bool createNewProject(const QString &name, const QString &filePath, int width, int height,
                          double frameRate, int audioSampleRate);
    bool openProject(const QString &filePath);
    bool saveProject();
    bool saveProjectAs(const QString &filePath);

    [[nodiscard]] static QString suggestFilePath(const QString &name, const QString &directory);

signals:
    void projectChanged();
    void filePathChanged();
    void saved(const QString &filePath);

private:
    bool writeProject(Project *project, const QString &filePath, QString *error) const;
    void installProject(std::unique_ptr<Project> project, const QString &filePath);
    bool fail(const QString &message);

    std::unique_ptr<Project> project_;
    QString filePath_;
    QString lastError_;
};

} // namespace Veyra
