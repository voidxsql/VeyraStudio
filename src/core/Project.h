#pragma once

#include "ProjectSettings.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <memory>

namespace Veyra {

/// The in-memory, non-destructive project document. Media is referenced, never
/// copied; the timeline is an opaque versioned JSON container for the editing
/// systems added in later phases.
class Project : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QDateTime createdAt READ createdAt NOTIFY metadataChanged)
    Q_PROPERTY(QDateTime modifiedAt READ modifiedAt NOTIFY metadataChanged)
    Q_PROPERTY(ProjectSettings *settings READ settings CONSTANT)
    Q_PROPERTY(MediaBinModel *mediaBin READ mediaBin CONSTANT)
    Q_PROPERTY(int mediaCount READ mediaCount NOTIFY mediaCountChanged)
    Q_PROPERTY(int mediaRevision READ mediaRevision NOTIFY mediaRevisionChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(QJsonObject timeline READ timeline NOTIFY timelineChanged)
    Q_PROPERTY(Veyra::Timeline *timelineModel READ timelineModel CONSTANT)
    Q_PROPERTY(bool hasTimelineContent READ hasTimelineContent NOTIFY timelineChanged)

public:
    explicit Project(QObject *parent = nullptr);

    [[nodiscard]] QString id() const { return id_; }
    [[nodiscard]] QString name() const { return name_; }
    [[nodiscard]] QDateTime createdAt() const { return createdAt_; }
    [[nodiscard]] QDateTime modifiedAt() const { return modifiedAt_; }
    [[nodiscard]] ProjectSettings *settings() const { return settings_; }
    [[nodiscard]] MediaBinModel *mediaBin() const { return mediaBin_; }
    [[nodiscard]] int mediaCount() const;
    [[nodiscard]] int mediaRevision() const { return mediaRevision_; }
    [[nodiscard]] bool dirty() const { return dirty_; }
    [[nodiscard]] QJsonObject timeline() const;
    [[nodiscard]] Timeline *timelineModel() const { return timeline_; }
    [[nodiscard]] bool hasTimelineContent() const;
    [[nodiscard]] const QHash<QString, BeatAnalysis> &beats() const { return beats_; }

    static std::unique_ptr<Project> createNew(const QString &name);
    static std::unique_ptr<Project> fromJson(const QJsonObject &root, QString *error);

    static bool validateName(const QString &name, QString *error);
    static QJsonObject emptyTimeline();

    bool setName(const QString &name, QString *error);
    bool setSettings(int width, int height, double frameRate, int audioSampleRate,
                     QString *error);
    bool setTimeline(const QJsonObject &timeline, QString *error);
    bool setBeatAnalysis(const QString &assetId, const BeatAnalysis &analysis);
    void clearBeatAnalysis(const QString &assetId);

    void markDirty();
    void setClean();
    void setModifiedNow();

    [[nodiscard]] QJsonObject toJson() const;

signals:
    void nameChanged();
    void metadataChanged();
    void mediaCountChanged();
    void mediaRevisionChanged();
    void mediaChanged();
    void dirtyChanged();
    void timelineChanged();
    void beatsChanged();

private:
    void connectModelSignals();
    void touch();

    QString id_;
    QString name_ = QStringLiteral("Untitled Project");
    QDateTime createdAt_;
    QDateTime modifiedAt_;
    ProjectSettings *settings_ = nullptr;
    MediaBinModel *mediaBin_ = nullptr;
    Timeline *timeline_ = nullptr;
    QJsonObject extraRootFields_;
    QJsonObject extraProjectFields_;
    QHash<QString, BeatAnalysis> beats_;
    bool dirty_ = false;
    bool loading_ = false;
    int mediaRevision_ = 0;
};

} // namespace Veyra
