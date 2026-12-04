#pragma once

#include "core/MediaAsset.h"
#include "creative/CreativeTypes.h"
#include "models/MediaBinModel.h"

#include <QAbstractListModel>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>
#include <optional>

class QUndoStack;

namespace Veyra {

class Timeline;

enum class TrackKind {
    Video,
    Audio,
};

QString trackKindKey(TrackKind kind);
TrackKind trackKindFromKey(const QString &key, bool *ok = nullptr);
QString trackKindLabel(TrackKind kind);

/// One non-destructive edit on a track. Timeline positions use integer frames
/// at the project frame rate; source ranges use microseconds so sources with a
/// different frame rate map without drift.
struct TimelineClip {
    QString id;
    QString assetId;
    qint64 startFrame = 0;
    qint64 sourceInUs = 0;
    qint64 sourceOutUs = 0;
    double speed = 1.0;
    double volume = 1.0;
    double fadeInSeconds = 0.0;
    double fadeOutSeconds = 0.0;
    double noiseReduction = 0.0;
    bool enabled = true;
    CreativeClip creative;
    QJsonObject extraFields;
};

struct TimelineTrack {
    QString id;
    QString name;
    TrackKind kind = TrackKind::Video;
    bool visible = true;
    bool muted = false;
    bool locked = false;
    QJsonObject extraFields;
    class TimelineClipModel *clips = nullptr;
};

/// The clip list for one track. Kept as a child model so QML can render each
/// lane without filtering or rebuilding the whole timeline.
class TimelineClipModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        ClipIdRole = Qt::UserRole + 1,
        AssetIdRole,
        TrackIdRole,
        NameRole,
        MediaTypeRole,
        StartFrameRole,
        EndFrameRole,
        DurationFramesRole,
        SourceInUsRole,
        SourceOutUsRole,
        SourceDurationUsRole,
        SpeedRole,
        VolumeRole,
        FadeInRole,
        FadeOutRole,
        NoiseReductionRole,
        EnabledRole,
        MissingRole,
        FilePathRole,
        EffectCountRole,
        HasTransitionRole,
        HasTextRole,
        HasMaskRole,
        SpeedCurveRole,
        EffectiveSpeedRole,
        SpeedReverseRole,
    };
    Q_ENUM(Roles)

    explicit TimelineClipModel(Timeline *timeline, const QString &trackId,
                               QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return clips_.size(); }
    [[nodiscard]] const QList<TimelineClip> &clips() const { return clips_; }
    [[nodiscard]] QList<TimelineClip> &clips() { return clips_; }
    [[nodiscard]] int indexOf(const QString &clipId) const;
    [[nodiscard]] bool contains(const QString &clipId) const;
    [[nodiscard]] TimelineClip *clip(const QString &clipId);

    void insertClip(const TimelineClip &clip);
    bool removeClip(const QString &clipId);
    void clear();
    void refreshAssetRoles();
    void refreshClip(const QString &clipId);

signals:
    void countChanged();

private:
    Timeline *timeline_ = nullptr;
    QString trackId_;
    QList<TimelineClip> clips_;
};

/// The authoritative multitrack document. It is a QAbstractListModel of tracks
/// so QML can render track headers directly, while each track exposes a clip
/// model. Edits are wrapped in QUndoStack commands.
class Timeline : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int trackCount READ trackCount NOTIFY countChanged)
    Q_PROPERTY(int clipCount READ clipCount NOTIFY clipCountChanged)
    Q_PROPERTY(qint64 playheadFrame READ playheadFrame WRITE setPlayheadFrame NOTIFY playheadFrameChanged)
    Q_PROPERTY(qint64 durationFrames READ durationFrames NOTIFY durationChanged)
    Q_PROPERTY(double fps READ fps NOTIFY fpsChanged)
    Q_PROPERTY(double viewZoom READ viewZoom WRITE setViewZoom NOTIFY viewChanged)
    Q_PROPERTY(double viewScrollX READ viewScrollX WRITE setViewScrollX NOTIFY viewChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoStateChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoStateChanged)
    Q_PROPERTY(QString redoText READ redoText NOTIFY undoStateChanged)
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    enum Roles {
        TrackIdRole = Qt::UserRole + 1,
        TrackNameRole,
        TrackKindRole,
        TrackKindLabelRole,
        TrackVisibleRole,
        TrackMutedRole,
        TrackLockedRole,
        TrackClipCountRole,
    };
    Q_ENUM(Roles)

    explicit Timeline(MediaBinModel *mediaBin, double fps, QObject *parent = nullptr);
    ~Timeline() override;

    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int trackCount() const { return tracks_.size(); }
    [[nodiscard]] int clipCount() const;
    [[nodiscard]] qint64 playheadFrame() const { return playheadFrame_; }
    [[nodiscard]] qint64 durationFrames() const;
    [[nodiscard]] double fps() const { return fps_; }
    [[nodiscard]] double viewZoom() const { return viewZoom_; }
    [[nodiscard]] double viewScrollX() const { return viewScrollX_; }
    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;
    [[nodiscard]] QString undoText() const;
    [[nodiscard]] QString redoText() const;
    [[nodiscard]] int revision() const { return revision_; }

    [[nodiscard]] const QList<TimelineTrack> &tracks() const { return tracks_; }
    Q_INVOKABLE [[nodiscard]] TimelineClipModel *clipsForTrack(const QString &trackId) const;
    Q_INVOKABLE [[nodiscard]] QVariantMap clipInfo(const QString &clipId) const;
    Q_INVOKABLE [[nodiscard]] QString trackIdForClip(const QString &clipId) const;
    Q_INVOKABLE [[nodiscard]] QString trackIdAt(int row) const;
    Q_INVOKABLE [[nodiscard]] QString trackKindAt(int row) const;
    Q_INVOKABLE [[nodiscard]] int trackIndexForId(const QString &trackId) const;
    [[nodiscard]] std::optional<TimelineTrack> trackById(const QString &trackId) const;
    [[nodiscard]] std::optional<TimelineClip> clipById(const QString &clipId,
                                                       QString *trackId = nullptr) const;
    [[nodiscard]] QList<TimelineClip> allClips() const;
    [[nodiscard]] QList<TimelineClip> clipsForAsset(const QString &assetId) const;
    [[nodiscard]] QStringList clipIdsForAsset(const QString &assetId) const;

    void setFps(double fps);
    [[nodiscard]] int audioSampleRate() const { return audioSampleRate_; }
    void setAudioSampleRate(int rate) { audioSampleRate_ = rate; }
    void setPlayheadFrame(qint64 frame);
    void setViewZoom(double zoom);
    void setViewScrollX(double scrollX);

    // Track editing
    QString addTrack(TrackKind kind, const QString &name = QString());
    Q_INVOKABLE QString addTrack(const QString &kind, const QString &name = QString());
    Q_INVOKABLE bool removeTrack(const QString &trackId);
    Q_INVOKABLE bool setTrackVisible(const QString &trackId, bool visible);
    Q_INVOKABLE bool setTrackMuted(const QString &trackId, bool muted);
    Q_INVOKABLE bool setTrackLocked(const QString &trackId, bool locked);
    Q_INVOKABLE bool renameTrack(const QString &trackId, const QString &name);

    // Clip editing
    Q_INVOKABLE QString addClip(const QString &assetId, const QString &trackId,
                                qint64 startFrame);
    Q_INVOKABLE QString addClipRange(const QString &assetId, const QString &trackId,
                                     qint64 startFrame, qint64 sourceInUs, qint64 sourceOutUs,
                                     double speed = 1.0, double volume = 1.0);
    Q_INVOKABLE bool moveClips(const QStringList &clipIds, const QString &anchorClipId,
                               const QString &targetTrackId, qint64 deltaFrames);
    Q_INVOKABLE bool trimClipStart(const QString &clipId, qint64 newStartFrame);
    Q_INVOKABLE bool trimClipEnd(const QString &clipId, qint64 newEndFrame);
    Q_INVOKABLE QStringList splitClips(const QStringList &clipIds, qint64 frame);
    Q_INVOKABLE QStringList duplicateClips(const QStringList &clipIds);
    Q_INVOKABLE bool removeClips(const QStringList &clipIds);
    Q_INVOKABLE bool removeClipsRipple(const QStringList &clipIds);
    Q_INVOKABLE bool setClipVolume(const QString &clipId, double volume);
    Q_INVOKABLE bool setClipFade(const QString &clipId, double fadeInSeconds,
                                 double fadeOutSeconds);
    Q_INVOKABLE bool setClipNoiseReduction(const QString &clipId, double amount);
    Q_INVOKABLE bool setClipSpeed(const QString &clipId, double speed);
    Q_INVOKABLE bool setClipEnabled(const QString &clipId, bool enabled);
    bool setClipCreative(const QString &clipId, const CreativeClip &creative,
                         const QString &commandText);

    [[nodiscard]] qint64 sourceUsForClipFrame(const TimelineClip &clip,
                                              qint64 timelineFrame) const;
    [[nodiscard]] double clipOutputFraction(const TimelineClip &clip,
                                            qint64 timelineFrame) const;
    [[nodiscard]] double effectiveClipSpeed(const TimelineClip &clip) const;

    Q_INVOKABLE [[nodiscard]] qint64 snapFrame(qint64 frame, qint64 thresholdFrames,
                                               const QStringList &excludeClipIds = {}) const;
    /// Beat markers mapped onto timeline frames. They participate in snapping
    /// alongside playhead and clip boundaries.
    void setBeatSnapFrames(const QVector<qint64> &frames);
    [[nodiscard]] qint64 framesForSourceUs(qint64 sourceUs, double speed = 1.0) const;
    [[nodiscard]] qint64 sourceUsForFrames(qint64 frames, double speed = 1.0) const;
    [[nodiscard]] qint64 clipDurationFrames(const TimelineClip &clip) const;
    [[nodiscard]] qint64 clipEndFrame(const TimelineClip &clip) const;
    Q_INVOKABLE [[nodiscard]] qint64 timeMsToFrame(qint64 ms) const;
    Q_INVOKABLE [[nodiscard]] qint64 frameToTimeMs(qint64 frame) const;
    Q_INVOKABLE [[nodiscard]] QString timecode(qint64 frame) const;
    Q_INVOKABLE [[nodiscard]] double framesToSeconds(qint64 frames) const;

    [[nodiscard]] QJsonObject documentJson() const;
    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject &json, QString *error);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearUndoHistory();

signals:
    void countChanged();
    void clipCountChanged();
    void playheadFrameChanged();
    void durationChanged();
    void fpsChanged();
    void viewChanged();
    void undoStateChanged();
    void changed();
    void trackPropertiesChanged(const QString &trackId);
    void clipsChanged();

private:
    friend class TimelineClipModel;
    friend class TimelineSnapshotCommand;

    struct Transaction {
        QJsonObject before;
        bool active = false;
    };

    void beginTransaction();
    bool endTransaction(const QString &text);
    void restoreDocument(const QJsonObject &json);
    void rebuildTracks();
    void buildDefaultTracks();
    void notifyClipsChanged();
    TimelineClip makeClip(const QString &assetId, qint64 startFrame, qint64 sourceInUs,
                          qint64 sourceOutUs, double speed, double volume);
    [[nodiscard]] qint64 minimumClipFrames() const;
    [[nodiscard]] qint64 assetDurationUs(const QString &assetId) const;
    bool moveClipInternal(const QString &clipId, const QString &targetTrackId, qint64 deltaFrames);

    MediaBinModel *mediaBin_ = nullptr;
    QList<TimelineTrack> tracks_;
    double fps_ = 30.0;
    int audioSampleRate_ = 48000;
    qint64 playheadFrame_ = 0;
    double viewZoom_ = 80.0;
    double viewScrollX_ = 0.0;
    QUndoStack *undoStack_ = nullptr;
    QJsonObject extraFields_;
    Transaction transaction_;
    bool restoring_ = false;
    int revision_ = 0;
    QVector<qint64> beatSnapFrames_;
};

} // namespace Veyra
