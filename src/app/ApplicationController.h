#pragma once

#include "core/MediaAsset.h"
#include "core/Project.h"
#include "models/RecentProjectsModel.h"
#include "models/TimelineModel.h"
#include "services/ExportService.h"
#include "services/CaptionService.h"
#include "services/MediaCacheService.h"
#include "services/PlaybackEngine.h"
#include "services/SettingsService.h"

#include <QAbstractItemModel>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace Veyra {

class MediaFilterModel;
class MediaProbeService;
class ProjectService;

/// The single QML-facing facade. QML never manipulates files or models
/// directly; every operation returns a plain result map with a human-readable
/// error so the interface can present precise feedback.
class ApplicationController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Veyra::Project *project READ project NOTIFY projectChanged)
    Q_PROPERTY(SettingsService *settings READ settings CONSTANT)
    Q_PROPERTY(RecentProjectsModel *recentProjects READ recentProjects CONSTANT)
    Q_PROPERTY(QAbstractItemModel *mediaModel READ mediaModel NOTIFY mediaModelChanged)
    Q_PROPERTY(int mediaCount READ mediaCount NOTIFY mediaCountChanged)
    Q_PROPERTY(int filteredMediaCount READ filteredMediaCount NOTIFY filteredMediaCountChanged)
    Q_PROPERTY(QString mediaFilter READ mediaFilter NOTIFY mediaFilterChanged)
    Q_PROPERTY(QString mediaTypeFilter READ mediaTypeFilter NOTIFY mediaTypeFilterChanged)
    Q_PROPERTY(int mediaRevision READ mediaRevision NOTIFY mediaRevisionChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY filePathChanged)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY windowTitleChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString statusKind READ statusKind NOTIFY statusMessageChanged)
    Q_PROPERTY(int activeProbes READ activeProbes NOTIFY activeProbesChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString ffmpegVersion READ ffmpegVersion CONSTANT)
    Q_PROPERTY(int projectFormatVersion READ projectFormatVersion CONSTANT)
    Q_PROPERTY(Veyra::Timeline *timelineModel READ timelineModel NOTIFY timelineModelChanged)
    Q_PROPERTY(Veyra::PlaybackEngine *playback READ playback CONSTANT)
    Q_PROPERTY(Veyra::ExportService *exportService READ exportService CONSTANT)
    Q_PROPERTY(int mediaCacheRevision READ mediaCacheRevision NOTIFY mediaCacheRevisionChanged)
    Q_PROPERTY(int activeCacheJobs READ activeCacheJobs NOTIFY mediaCacheRevisionChanged)
    Q_PROPERTY(int previewRevision READ previewRevision NOTIFY previewRevisionChanged)
    Q_PROPERTY(QString previewSource READ previewSource NOTIFY previewRevisionChanged)

public:
    ApplicationController(SettingsService *settings, ProjectService *projects,
                          MediaProbeService *probes, RecentProjectsModel *recentProjects,
                          MediaCacheService *cache = nullptr, PlaybackEngine *playback = nullptr,
                          QObject *parent = nullptr);

    [[nodiscard]] Project *project() const;
    [[nodiscard]] SettingsService *settings() const { return settings_; }
    [[nodiscard]] RecentProjectsModel *recentProjects() const { return recentProjects_; }
    [[nodiscard]] QAbstractItemModel *mediaModel() const;
    [[nodiscard]] int mediaCount() const;
    [[nodiscard]] int filteredMediaCount() const;
    [[nodiscard]] QString mediaFilter() const;
    [[nodiscard]] QString mediaTypeFilter() const;
    [[nodiscard]] int mediaRevision() const;
    [[nodiscard]] bool dirty() const;
    [[nodiscard]] QString filePath() const;
    [[nodiscard]] QString windowTitle() const;
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }
    [[nodiscard]] QString statusKind() const { return statusKind_; }
    [[nodiscard]] int activeProbes() const;
    [[nodiscard]] QString appVersion() const;
    [[nodiscard]] QString qtVersion() const;
    [[nodiscard]] QString ffmpegVersion() const;
    [[nodiscard]] int projectFormatVersion() const;
    [[nodiscard]] Timeline *timelineModel() const { return timeline_; }
    [[nodiscard]] PlaybackEngine *playback() const { return playback_; }
    [[nodiscard]] ExportService *exportService() const { return exportService_; }
    [[nodiscard]] int mediaCacheRevision() const { return mediaCacheRevision_; }
    [[nodiscard]] int activeCacheJobs() const;
    [[nodiscard]] int previewRevision() const { return previewRevision_; }
    [[nodiscard]] QString previewSource() const;

    Q_INVOKABLE QVariantMap restoreLastSessionIfRequested();
    Q_INVOKABLE QVariantMap createProject(const QString &name, const QString &directory, int width,
                                         int height, double frameRate, int audioSampleRate);
    Q_INVOKABLE QVariantMap openProject(const QUrl &url);
    Q_INVOKABLE QVariantMap openProjectPath(const QString &path);
    Q_INVOKABLE QVariantMap saveProject();
    Q_INVOKABLE QVariantMap saveProjectAs(const QUrl &url);
    Q_INVOKABLE QVariantMap importMedia(const QVariantList &urls);
    Q_INVOKABLE bool removeMedia(const QString &assetId);
    Q_INVOKABLE QVariantMap updateProjectSettings(const QString &name, int width, int height,
                                                  double frameRate, int audioSampleRate);
    Q_INVOKABLE void setMediaFilter(const QString &text);
    Q_INVOKABLE void setMediaTypeFilter(const QString &mediaType);
    Q_INVOKABLE QVariantMap mediaDetails(const QString &assetId) const;
    Q_INVOKABLE QString thumbnailUrl(const QString &assetId) const;
    Q_INVOKABLE QVariantList waveformPeaks(const QString &assetId) const;
    Q_INVOKABLE QVariantMap addClipAt(const QString &assetId, const QString &trackId,
                                      qint64 startFrame);
    Q_INVOKABLE QVariantMap insertClipAtPlayhead(const QString &assetId, const QString &trackId);
    Q_INVOKABLE QVariantMap appendClipToTrack(const QString &assetId, const QString &trackId);
    Q_INVOKABLE QVariantMap insertMediaAtPlayhead(const QString &assetId);
    Q_INVOKABLE QVariantMap appendMediaToTimeline(const QString &assetId);

    /// Scans the configured music folder and the system music locations for
    /// audio files that can be dropped straight onto the timeline.
    Q_INVOKABLE QVariantList musicLibrary() const;
    Q_INVOKABLE QVariantMap addMusicToTimeline(const QString &path);

    // Captions. Speech recognition runs locally through whisper.cpp or the
    // openai-whisper CLI; SRT import and editing work without any engine.
    Q_INVOKABLE QVariantMap captionEngineInfo() const;
    Q_INVOKABLE QVariantMap startCaptions(const QString &clipId, const QString &language);
    Q_INVOKABLE void cancelCaptions();
    Q_INVOKABLE QVariantMap importCaptions(const QString &clipId, const QUrl &url);
    Q_INVOKABLE QVariantMap setCaptionsEnabled(const QString &clipId, bool enabled);
    Q_INVOKABLE QVariantMap updateCaptionCue(const QString &clipId, int index,
                                             const QString &text);
    Q_INVOKABLE QVariantMap removeCaptionCue(const QString &clipId, int index);
    Q_INVOKABLE QVariantMap setCaptionStyle(const QString &clipId, const QVariantMap &style);
    Q_INVOKABLE QVariantMap clearCaptions(const QString &clipId);
    Q_INVOKABLE QVariantMap exportCaptions(const QString &clipId, const QUrl &url);
    Q_INVOKABLE void showToast(const QString &message, const QString &kind);
    void notifyPreviewFrame();
    Q_INVOKABLE QVariantMap relinkMedia(const QString &assetId, const QUrl &url);
    Q_INVOKABLE void requestMediaCaches(const QString &assetId);

    // Creative engine facade. The creative document is exchanged as JSON so a
    // single, versioned serialiser is shared by preview, project files, undo
    // and the interface.
    Q_INVOKABLE QVariantMap creativeCatalog() const;
    Q_INVOKABLE QVariantMap creativeState(const QString &clipId) const;
    Q_INVOKABLE QVariantMap setCreative(const QString &clipId, const QVariantMap &creative,
                                        const QString &command = QString());
    Q_INVOKABLE QVariantMap addCreativeEffect(const QString &clipId, const QString &effectId);
    Q_INVOKABLE QVariantMap removeCreativeEffect(const QString &clipId,
                                                 const QString &instanceId);
    Q_INVOKABLE QVariantMap setCreativeEffectParameter(const QString &clipId,
                                                       const QString &instanceId,
                                                       const QString &parameter,
                                                       const QVariant &value);
    Q_INVOKABLE QVariantMap setCreativeEffectEnabled(const QString &clipId,
                                                     const QString &instanceId, bool enabled);
    Q_INVOKABLE QVariantList creativePresets() const;
    Q_INVOKABLE QVariantMap applyCreativePreset(const QString &clipId, const QString &presetId);
    Q_INVOKABLE QVariantMap duplicateCreativeEffect(const QString &clipId,
                                                    const QString &instanceId);
    Q_INVOKABLE QVariantMap moveCreativeEffect(const QString &clipId,
                                               const QString &instanceId, int direction);
    Q_INVOKABLE QVariantMap resetCreativeEffect(const QString &clipId,
                                                const QString &instanceId);
    Q_INVOKABLE QVariantMap addCreativeEffectInstance(const QString &clipId,
                                                      const QVariantMap &instance);
    Q_INVOKABLE QVariantMap setClipSpeedCurvePoints(const QString &clipId,
                                                    const QVariantList &points, bool reverse);
    Q_INVOKABLE QVariantMap setClipSpeedCurve(const QString &clipId, const QString &presetId,
                                              double baseSpeed, bool reverse);
    Q_INVOKABLE QVariantMap setClipTransition(const QString &clipId, const QString &side,
                                              const QString &type, double durationFrames);
    Q_INVOKABLE QVariantMap setClipText(const QString &clipId, const QVariantMap &text);
    Q_INVOKABLE QVariantMap setClipMask(const QString &clipId, const QVariantMap &mask);
    Q_INVOKABLE QVariantMap setClipTransform(const QString &clipId, const QVariantMap &transform);
    Q_INVOKABLE QVariantMap setClipKeyframe(const QString &clipId, const QString &channel,
                                            double frame, double value,
                                            const QString &interpolation);
    Q_INVOKABLE QVariantMap moveClipKeyframe(const QString &clipId, const QString &channel,
                                             double fromFrame, double toFrame);
    Q_INVOKABLE QVariantMap removeClipKeyframe(const QString &clipId, const QString &channel,
                                               double frame);
    Q_INVOKABLE QVariantMap clearClipAnimation(const QString &clipId, const QString &channel);
    Q_INVOKABLE QVariantMap saveCreativePreset(const QString &name, const QString &category,
                                               const QVariantMap &creative);
    Q_INVOKABLE bool deleteCreativePreset(const QString &presetId);
    Q_INVOKABLE QVariantMap exportCreativePreset(const QString &presetId, const QUrl &url);
    Q_INVOKABLE QVariantMap importCreativePreset(const QUrl &url);
    Q_INVOKABLE QVariantMap analyzeAudioBeats(const QString &assetId, double sensitivity = 0.5);
    Q_INVOKABLE QVariantMap clipBeats(const QString &clipId) const;
    Q_INVOKABLE bool clearClipBeats(const QString &clipId);

    // Export facade. The service owns the worker; the controller supplies the
    // project canvas and reports the outcome through the normal status path.
    Q_INVOKABLE QVariantMap exportDefaults() const;
    Q_INVOKABLE QVariantMap startExport(const QVariantMap &options);
    Q_INVOKABLE void cancelExport();

    Q_INVOKABLE QString suggestedProjectPath(const QString &name, const QString &directory) const;
    Q_INVOKABLE QUrl toUrl(const QString &path) const;
    Q_INVOKABLE QString toLocalPath(const QUrl &url) const;
    Q_INVOKABLE QUrl defaultFolderUrl() const;
    Q_INVOKABLE QUrl projectFolderUrl() const;
    Q_INVOKABLE bool fileExists(const QString &path) const;
    Q_INVOKABLE void revealInFileManager(const QString &path);

signals:
    void projectChanged();
    void mediaModelChanged();
    void mediaCountChanged();
    void filteredMediaCountChanged();
    void mediaFilterChanged();
    void mediaTypeFilterChanged();
    void mediaRevisionChanged();
    void dirtyChanged();
    void filePathChanged();
    void windowTitleChanged();
    void statusMessageChanged();
    void activeProbesChanged();
    void timelineModelChanged();
    void mediaCacheRevisionChanged();
    void previewRevisionChanged();
    void creativeChanged();
    void beatsChanged();
    void captionsProgress(const QString &message);
    void captionsFinished(bool ok, const QString &error, const QString &clipId);
    void toastRequested(const QString &message, const QString &kind);

private:
    void attachProject(Project *project);
    void setStatus(const QString &message, const QString &kind = QStringLiteral("info"));
    void announce(const QString &message, const QString &kind = QStringLiteral("info"));
    void handleProbeFinished(const QString &assetId, const QVariantMap &metadata,
                             const QString &error);
    void registerRecentProject();
    void probeMissingAssets();
    void requestAssetCaches(const MediaAsset &asset);
    void connectPlayback();
    void syncPlaybackCanvas();
    QVariantMap mutateCreative(const QString &clipId, const QString &command,
                               const std::function<void(CreativeClip &)> &mutation);
    QVariantMap creativeResult(bool ok, const QString &error = QString()) const;
    void refreshBeatSnapFrames();
    [[nodiscard]] QString assetIdForClip(const QString &clipId) const;

    SettingsService *settings_ = nullptr;
    ProjectService *projects_ = nullptr;
    MediaProbeService *probes_ = nullptr;
    RecentProjectsModel *recentProjects_ = nullptr;
    MediaFilterModel *mediaFilter_ = nullptr;
    Project *project_ = nullptr;
    MediaCacheService *cache_ = nullptr;
    PlaybackEngine *playback_ = nullptr;
    ExportService *exportService_ = nullptr;
    CaptionService *captionService_ = nullptr;
    QString pendingCaptionClipId_;
    Timeline *timeline_ = nullptr;
    QMetaObject::Connection timelineChangedConnection_;
    QMetaObject::Connection timelinePlayheadConnection_;
    QMetaObject::Connection timelineClipsConnection_;
    QMetaObject::Connection settingsPlaybackConnection_;
    bool syncingPlayhead_ = false;
    int mediaCacheRevision_ = 0;
    int previewRevision_ = 0;
    QString statusMessage_ = QStringLiteral("Ready");
    QString statusKind_ = QStringLiteral("info");
};

} // namespace Veyra
