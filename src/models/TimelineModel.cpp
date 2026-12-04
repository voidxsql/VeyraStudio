#include "TimelineModel.h"

#include "core/Version.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <QUndoCommand>
#include <QUndoStack>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <limits>

namespace Veyra {
namespace {

constexpr double kMinimumSpeed = 0.1;
constexpr double kMaximumSpeed = 16.0;
constexpr double kMaximumVolume = 4.0;
constexpr qint64 kDefaultImageDurationUs = 5'000'000;

QString makeId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QJsonObject clipJson(const TimelineClip &clip)
{
    QJsonObject json = clip.extraFields;
    json.insert(QStringLiteral("id"), clip.id);
    json.insert(QStringLiteral("assetId"), clip.assetId);
    json.insert(QStringLiteral("startFrame"), clip.startFrame);
    json.insert(QStringLiteral("sourceInUs"), clip.sourceInUs);
    json.insert(QStringLiteral("sourceOutUs"), clip.sourceOutUs);
    json.insert(QStringLiteral("speed"), clip.speed);
    json.insert(QStringLiteral("volume"), clip.volume);
    json.insert(QStringLiteral("fadeInSeconds"), clip.fadeInSeconds);
    json.insert(QStringLiteral("fadeOutSeconds"), clip.fadeOutSeconds);
    json.insert(QStringLiteral("noiseReduction"), clip.noiseReduction);
    json.insert(QStringLiteral("enabled"), clip.enabled);
    if (!clip.creative.isEmpty()) {
        json.insert(QStringLiteral("creative"), clip.creative.toJson());
    }
    return json;
}

} // namespace

QString trackKindKey(TrackKind kind)
{
    return kind == TrackKind::Audio ? QStringLiteral("audio") : QStringLiteral("video");
}

TrackKind trackKindFromKey(const QString &key, bool *ok)
{
    if (key == QLatin1String("video")) {
        if (ok) {
            *ok = true;
        }
        return TrackKind::Video;
    }
    if (key == QLatin1String("audio")) {
        if (ok) {
            *ok = true;
        }
        return TrackKind::Audio;
    }
    if (ok) {
        *ok = false;
    }
    return TrackKind::Video;
}

QString trackKindLabel(TrackKind kind)
{
    return kind == TrackKind::Audio ? QStringLiteral("Audio") : QStringLiteral("Video");
}

TrackKind trackKindFromUserKey(const QString &key, bool *ok)
{
    if (key == QLatin1String("audio") || key == QLatin1String("A")) {
        if (ok) {
            *ok = true;
        }
        return TrackKind::Audio;
    }
    if (key == QLatin1String("video") || key == QLatin1String("V")) {
        if (ok) {
            *ok = true;
        }
        return TrackKind::Video;
    }
    if (ok) {
        *ok = false;
    }
    return TrackKind::Video;
}

// ---------------------------------------------------------------------------
// TimelineClipModel
// ---------------------------------------------------------------------------

TimelineClipModel::TimelineClipModel(Timeline *timeline, const QString &trackId, QObject *parent)
    : QAbstractListModel(parent)
    , timeline_(timeline)
    , trackId_(trackId)
{
}

int TimelineClipModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : clips_.size();
}

int TimelineClipModel::indexOf(const QString &clipId) const
{
    for (int i = 0; i < clips_.size(); ++i) {
        if (clips_.at(i).id == clipId) {
            return i;
        }
    }
    return -1;
}

bool TimelineClipModel::contains(const QString &clipId) const
{
    return indexOf(clipId) >= 0;
}

TimelineClip *TimelineClipModel::clip(const QString &clipId)
{
    const int row = indexOf(clipId);
    return row >= 0 ? &clips_[row] : nullptr;
}

QVariant TimelineClipModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= clips_.size() || !timeline_) {
        return {};
    }
    const TimelineClip &clip = clips_.at(index.row());
    const auto asset = timeline_->mediaBin_ ? timeline_->mediaBin_->assetById(clip.assetId)
                                            : std::nullopt;
    const bool missing = !asset.has_value() || !asset->fileExists;

    switch (role) {
    case ClipIdRole:
        return clip.id;
    case AssetIdRole:
        return clip.assetId;
    case TrackIdRole:
        return trackId_;
    case NameRole:
        return asset.has_value() ? asset->name : QStringLiteral("Missing media");
    case MediaTypeRole:
        return asset.has_value() ? asset->typeKey() : QStringLiteral("missing");
    case StartFrameRole:
        return clip.startFrame;
    case EndFrameRole:
        return timeline_->clipEndFrame(clip);
    case DurationFramesRole:
        return timeline_->clipDurationFrames(clip);
    case SourceInUsRole:
        return clip.sourceInUs;
    case SourceOutUsRole:
        return clip.sourceOutUs;
    case SourceDurationUsRole:
        return clip.sourceOutUs - clip.sourceInUs;
    case SpeedRole:
        return clip.speed;
    case VolumeRole:
        return clip.volume;
    case FadeInRole:
        return clip.fadeInSeconds;
    case FadeOutRole:
        return clip.fadeOutSeconds;
    case NoiseReductionRole:
        return clip.noiseReduction;
    case EnabledRole:
        return clip.enabled;
    case MissingRole:
        return missing;
    case FilePathRole:
        return asset.has_value() ? asset->filePath : QString();
    case EffectCountRole:
        return clip.creative.effects.size();
    case HasTransitionRole:
        return !clip.creative.transitionIn.type.isEmpty()
               || !clip.creative.transitionOut.type.isEmpty();
    case HasTextRole:
        return clip.creative.text.enabled;
    case HasMaskRole:
        return clip.creative.mask.enabled;
    case SpeedCurveRole:
        return clip.creative.speed.enabled;
    case EffectiveSpeedRole:
        return timeline_->effectiveClipSpeed(clip);
    case SpeedReverseRole:
        return clip.creative.speed.reverse;
    default:
        return {};
    }
}

QHash<int, QByteArray> TimelineClipModel::roleNames() const
{
    return {
        {ClipIdRole, "clipId"},
        {AssetIdRole, "assetId"},
        {TrackIdRole, "trackId"},
        {NameRole, "name"},
        {MediaTypeRole, "mediaType"},
        {StartFrameRole, "startFrame"},
        {EndFrameRole, "endFrame"},
        {DurationFramesRole, "durationFrames"},
        {SourceInUsRole, "sourceInUs"},
        {SourceOutUsRole, "sourceOutUs"},
        {SourceDurationUsRole, "sourceDurationUs"},
        {SpeedRole, "speed"},
        {VolumeRole, "volume"},
        {FadeInRole, "fadeInSeconds"},
        {FadeOutRole, "fadeOutSeconds"},
        {NoiseReductionRole, "noiseReduction"},
        {EnabledRole, "enabled"},
        {MissingRole, "missing"},
        {FilePathRole, "filePath"},
        {EffectCountRole, "effectCount"},
        {HasTransitionRole, "hasTransition"},
        {HasTextRole, "hasText"},
        {HasMaskRole, "hasMask"},
        {SpeedCurveRole, "speedCurve"},
        {EffectiveSpeedRole, "effectiveSpeed"},
        {SpeedReverseRole, "speedReverse"},
    };
}

void TimelineClipModel::insertClip(const TimelineClip &clip)
{
    const int row = clips_.size();
    beginInsertRows(QModelIndex(), row, row);
    clips_.append(clip);
    endInsertRows();
    emit countChanged();
}

bool TimelineClipModel::removeClip(const QString &clipId)
{
    const int row = indexOf(clipId);
    if (row < 0) {
        return false;
    }
    beginRemoveRows(QModelIndex(), row, row);
    clips_.removeAt(row);
    endRemoveRows();
    emit countChanged();
    return true;
}

void TimelineClipModel::clear()
{
    if (clips_.isEmpty()) {
        return;
    }
    beginResetModel();
    clips_.clear();
    endResetModel();
    emit countChanged();
}

void TimelineClipModel::refreshAssetRoles()
{
    if (clips_.isEmpty()) {
        return;
    }
    emit dataChanged(index(0), index(clips_.size() - 1));
}

void TimelineClipModel::refreshClip(const QString &clipId)
{
    const int row = indexOf(clipId);
    if (row < 0) {
        return;
    }
    emit dataChanged(index(row), index(row));
}

// ---------------------------------------------------------------------------
// Undo command: snapshots keep every edit exact and corruption-free.
// ---------------------------------------------------------------------------

class TimelineSnapshotCommand : public QUndoCommand
{
public:
    TimelineSnapshotCommand(Timeline *timeline, QJsonObject before, QJsonObject after,
                            const QString &text)
        : QUndoCommand(text)
        , timeline_(timeline)
        , before_(std::move(before))
        , after_(std::move(after))
    {
    }

    void undo() override { timeline_->restoreDocument(before_); }

    void redo() override
    {
        // push() calls redo() once, but the edit that produced `after_` has
        // already been applied. Rebuilding a second time is wasted work.
        if (firstRedo_) {
            firstRedo_ = false;
            return;
        }
        timeline_->restoreDocument(after_);
    }

private:
    Timeline *timeline_ = nullptr;
    QJsonObject before_;
    QJsonObject after_;
    bool firstRedo_ = true;
};

// ---------------------------------------------------------------------------
// Timeline
// ---------------------------------------------------------------------------

Timeline::Timeline(MediaBinModel *mediaBin, double fps, QObject *parent)
    : QAbstractListModel(parent)
    , mediaBin_(mediaBin)
    , fps_(fps > 0.0 ? fps : 30.0)
    , undoStack_(new QUndoStack(this))
{
    // Snapshots are whole-document JSON, so cap the history to keep memory
    // predictable on long editing sessions.
    undoStack_->setUndoLimit(200);
    connect(undoStack_, &QUndoStack::canUndoChanged, this, &Timeline::undoStateChanged);
    connect(undoStack_, &QUndoStack::canRedoChanged, this, &Timeline::undoStateChanged);
    connect(undoStack_, &QUndoStack::undoTextChanged, this, &Timeline::undoStateChanged);
    connect(undoStack_, &QUndoStack::redoTextChanged, this, &Timeline::undoStateChanged);

    if (mediaBin_) {
        connect(mediaBin_, &QAbstractItemModel::dataChanged, this, [this] {
            for (TimelineTrack &track : tracks_) {
                track.clips->refreshAssetRoles();
            }
            notifyClipsChanged();
        });
        connect(mediaBin_, &MediaBinModel::assetRemoved, this, [this] {
            for (TimelineTrack &track : tracks_) {
                track.clips->refreshAssetRoles();
            }
            notifyClipsChanged();
        });
    }

    buildDefaultTracks();
}

void Timeline::buildDefaultTracks()
{
    // Tracks are built here (not through the undoable API) so a new project is
    // born with a sensible stack and no undo history.
    auto addDefaultTrack = [this](TrackKind kind, const QString &name) {
        TimelineTrack track;
        track.id = makeId();
        track.name = name;
        track.kind = kind;
        track.clips = new TimelineClipModel(this, track.id, this);
        tracks_.append(track);
    };
    addDefaultTrack(TrackKind::Video, QStringLiteral("Overlay"));
    addDefaultTrack(TrackKind::Video, QStringLiteral("Video 1"));
    addDefaultTrack(TrackKind::Audio, QStringLiteral("Audio 1"));
}

Timeline::~Timeline() = default;

int Timeline::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : tracks_.size();
}

QVariant Timeline::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= tracks_.size()) {
        return {};
    }
    const TimelineTrack &track = tracks_.at(index.row());
    switch (role) {
    case TrackIdRole:
        return track.id;
    case TrackNameRole:
        return track.name;
    case TrackKindRole:
        return trackKindKey(track.kind);
    case TrackKindLabelRole:
        return trackKindLabel(track.kind);
    case TrackVisibleRole:
        return track.visible;
    case TrackMutedRole:
        return track.muted;
    case TrackLockedRole:
        return track.locked;
    case TrackClipCountRole:
        return track.clips ? track.clips->count() : 0;
    default:
        return {};
    }
}

QHash<int, QByteArray> Timeline::roleNames() const
{
    return {
        {TrackIdRole, "trackId"},
        {TrackNameRole, "name"},
        {TrackKindRole, "kind"},
        {TrackKindLabelRole, "kindLabel"},
        {TrackVisibleRole, "trackVisible"},
        {TrackMutedRole, "muted"},
        {TrackLockedRole, "locked"},
        {TrackClipCountRole, "clipCount"},
    };
}

int Timeline::clipCount() const
{
    int count = 0;
    for (const TimelineTrack &track : tracks_) {
        count += track.clips ? track.clips->count() : 0;
    }
    return count;
}

qint64 Timeline::durationFrames() const
{
    qint64 end = 0;
    for (const TimelineTrack &track : tracks_) {
        if (!track.clips) {
            continue;
        }
        for (const TimelineClip &clip : track.clips->clips()) {
            end = std::max(end, clipEndFrame(clip));
        }
    }
    return end;
}

bool Timeline::canUndo() const
{
    return undoStack_->canUndo();
}

bool Timeline::canRedo() const
{
    return undoStack_->canRedo();
}

QString Timeline::undoText() const
{
    return undoStack_->undoText();
}

QString Timeline::redoText() const
{
    return undoStack_->redoText();
}

TimelineClipModel *Timeline::clipsForTrack(const QString &trackId) const
{
    for (const TimelineTrack &track : tracks_) {
        if (track.id == trackId) {
            return track.clips;
        }
    }
    return nullptr;
}

std::optional<TimelineTrack> Timeline::trackById(const QString &trackId) const
{
    for (const TimelineTrack &track : tracks_) {
        if (track.id == trackId) {
            return track;
        }
    }
    return std::nullopt;
}

std::optional<TimelineClip> Timeline::clipById(const QString &clipId, QString *trackId) const
{
    for (const TimelineTrack &track : tracks_) {
        if (!track.clips) {
            continue;
        }
        const int row = track.clips->indexOf(clipId);
        if (row >= 0) {
            if (trackId) {
                *trackId = track.id;
            }
            return track.clips->clips().at(row);
        }
    }
    return std::nullopt;
}

QList<TimelineClip> Timeline::allClips() const
{
    QList<TimelineClip> result;
    for (const TimelineTrack &track : tracks_) {
        if (track.clips) {
            result.append(track.clips->clips());
        }
    }
    return result;
}

QList<TimelineClip> Timeline::clipsForAsset(const QString &assetId) const
{
    QList<TimelineClip> result;
    for (const TimelineClip &clip : allClips()) {
        if (clip.assetId == assetId) {
            result.append(clip);
        }
    }
    return result;
}

QStringList Timeline::clipIdsForAsset(const QString &assetId) const
{
    QStringList result;
    for (const TimelineClip &clip : allClips()) {
        if (clip.assetId == assetId) {
            result.append(clip.id);
        }
    }
    return result;
}

QString Timeline::trackIdAt(int row) const
{
    return row >= 0 && row < tracks_.size() ? tracks_.at(row).id : QString();
}

QString Timeline::trackKindAt(int row) const
{
    return row >= 0 && row < tracks_.size() ? trackKindKey(tracks_.at(row).kind)
                                            : QString();
}

int Timeline::trackIndexForId(const QString &trackId) const
{
    for (int i = 0; i < tracks_.size(); ++i) {
        if (tracks_.at(i).id == trackId) {
            return i;
        }
    }
    return -1;
}

QString Timeline::trackIdForClip(const QString &clipId) const
{
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    Q_UNUSED(clip);
    return trackId;
}

QVariantMap Timeline::clipInfo(const QString &clipId) const
{
    QVariantMap info;
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    if (!clip.has_value()) {
        return info;
    }
    const auto track = trackById(trackId);
    const auto asset = mediaBin_ ? mediaBin_->assetById(clip->assetId) : std::nullopt;
    const qint64 duration = clipDurationFrames(*clip);
    info.insert(QStringLiteral("clipId"), clip->id);
    info.insert(QStringLiteral("assetId"), clip->assetId);
    info.insert(QStringLiteral("trackId"), trackId);
    info.insert(QStringLiteral("trackName"), track.has_value() ? track->name : QString());
    info.insert(QStringLiteral("trackKind"), track.has_value() ? trackKindKey(track->kind)
                                                               : QStringLiteral("video"));
    info.insert(QStringLiteral("name"), asset.has_value() ? asset->name
                                                          : QStringLiteral("Missing media"));
    info.insert(QStringLiteral("mediaType"), asset.has_value() ? asset->typeKey()
                                                               : QStringLiteral("missing"));
    info.insert(QStringLiteral("filePath"), asset.has_value() ? asset->filePath : QString());
    info.insert(QStringLiteral("missing"), !asset.has_value() || !asset->fileExists);
    info.insert(QStringLiteral("startFrame"), clip->startFrame);
    info.insert(QStringLiteral("endFrame"), clipEndFrame(*clip));
    info.insert(QStringLiteral("durationFrames"), duration);
    info.insert(QStringLiteral("startTimecode"), timecode(clip->startFrame));
    info.insert(QStringLiteral("durationTimecode"), timecode(duration));
    info.insert(QStringLiteral("durationSeconds"), framesToSeconds(duration));
    info.insert(QStringLiteral("sourceInUs"), clip->sourceInUs);
    info.insert(QStringLiteral("sourceOutUs"), clip->sourceOutUs);
    info.insert(QStringLiteral("speed"), clip->speed);
    info.insert(QStringLiteral("volume"), clip->volume);
    info.insert(QStringLiteral("fadeInSeconds"), clip->fadeInSeconds);
    info.insert(QStringLiteral("fadeOutSeconds"), clip->fadeOutSeconds);
    info.insert(QStringLiteral("noiseReduction"), clip->noiseReduction);
    info.insert(QStringLiteral("enabled"), clip->enabled);
    info.insert(QStringLiteral("trackMuted"), track.has_value() ? track->muted : false);
    info.insert(QStringLiteral("trackLocked"), track.has_value() ? track->locked : false);
    info.insert(QStringLiteral("trackVisible"), track.has_value() ? track->visible : true);
    info.insert(QStringLiteral("effectiveSpeed"), effectiveClipSpeed(*clip));
    info.insert(QStringLiteral("effectCount"), clip->creative.effects.size());
    info.insert(QStringLiteral("hasTransition"), !clip->creative.transitionIn.type.isEmpty()
                                                    || !clip->creative.transitionOut.type.isEmpty());
    info.insert(QStringLiteral("transitionType"),
                !clip->creative.transitionIn.type.isEmpty()
                    ? clip->creative.transitionIn.type
                    : clip->creative.transitionOut.type);
    info.insert(QStringLiteral("textEnabled"), clip->creative.text.enabled);
    info.insert(QStringLiteral("textContent"), clip->creative.text.text);
    info.insert(QStringLiteral("maskEnabled"), clip->creative.mask.enabled);
    info.insert(QStringLiteral("speedCurveEnabled"), clip->creative.speed.enabled);
    info.insert(QStringLiteral("speedReverse"), clip->creative.speed.reverse);
    info.insert(QStringLiteral("creative"), clip->creative.toJson().toVariantMap());
    info.insert(QStringLiteral("fps"), fps_);
    return info;
}

void Timeline::setFps(double fps)
{
    if (fps <= 0.0 || qFuzzyCompare(fps, fps_)) {
        return;
    }
    const double factor = fps / fps_;
    fps_ = fps;

    // Timeline positions are stored in frames, so a frame-rate change has to
    // preserve wall-clock time for every clip and for the playhead. Source
    // ranges are already in microseconds and do not need rescaling.
    for (TimelineTrack &track : tracks_) {
        if (!track.clips) {
            continue;
        }
        bool touched = false;
        for (TimelineClip &clip : track.clips->clips()) {
            const qint64 scaled =
                std::max<qint64>(0, std::llround(static_cast<double>(clip.startFrame) * factor));
            if (scaled != clip.startFrame) {
                clip.startFrame = scaled;
                touched = true;
            }
        }
        if (touched) {
            track.clips->refreshAssetRoles();
        }
    }
    const qint64 scaledPlayhead =
        std::max<qint64>(0, std::llround(static_cast<double>(playheadFrame_) * factor));
    if (scaledPlayhead != playheadFrame_) {
        playheadFrame_ = scaledPlayhead;
        emit playheadFrameChanged();
    }

    // Snapshots do not store the frame rate, so undoing across a rate change
    // would restore frames under the wrong clock. Start a clean history.
    undoStack_->clear();
    emit undoStateChanged();
    emit fpsChanged();
    emit durationChanged();
    notifyClipsChanged();
}

void Timeline::setPlayheadFrame(qint64 frame)
{
    frame = std::max<qint64>(0, frame);
    if (frame == playheadFrame_) {
        return;
    }
    playheadFrame_ = frame;
    emit playheadFrameChanged();
}

void Timeline::setViewZoom(double zoom)
{
    zoom = std::clamp(zoom, 8.0, 1200.0);
    if (qFuzzyCompare(zoom, viewZoom_)) {
        return;
    }
    viewZoom_ = zoom;
    emit viewChanged();
}

void Timeline::setViewScrollX(double scrollX)
{
    scrollX = std::max(0.0, scrollX);
    if (qFuzzyCompare(scrollX, viewScrollX_)) {
        return;
    }
    viewScrollX_ = scrollX;
    emit viewChanged();
}

qint64 Timeline::framesForSourceUs(qint64 sourceUs, double speed) const
{
    if (sourceUs <= 0 || speed <= 0.0) {
        return 0;
    }
    const double frames = static_cast<double>(sourceUs) / 1'000'000.0 * fps_ / speed;
    return std::max<qint64>(1, static_cast<qint64>(std::llround(frames)));
}

qint64 Timeline::sourceUsForFrames(qint64 frames, double speed) const
{
    if (frames <= 0) {
        return 0;
    }
    const double us = static_cast<double>(frames) / fps_ * 1'000'000.0 * speed;
    return std::max<qint64>(1, static_cast<qint64>(std::llround(us)));
}

qint64 Timeline::clipDurationFrames(const TimelineClip &clip) const
{
    return framesForSourceUs(clip.sourceOutUs - clip.sourceInUs, effectiveClipSpeed(clip));
}

double Timeline::effectiveClipSpeed(const TimelineClip &clip) const
{
    return clip.creative.effectiveSpeed(clip.speed);
}

double Timeline::clipOutputFraction(const TimelineClip &clip, qint64 timelineFrame) const
{
    const qint64 duration = clipDurationFrames(clip);
    if (duration <= 0) {
        return 0.0;
    }
    return std::clamp(static_cast<double>(timelineFrame - clip.startFrame) / duration, 0.0, 1.0);
}

qint64 Timeline::sourceUsForClipFrame(const TimelineClip &clip, qint64 timelineFrame) const
{
    const qint64 span = std::max<qint64>(1, clip.sourceOutUs - clip.sourceInUs);
    if (clip.creative.speed.enabled && !clip.creative.speed.points.isEmpty()) {
        const double fraction = clipOutputFraction(clip, timelineFrame);
        const qint64 mapped =
            clip.startFrame + clipDurationFrames(clip) <= timelineFrame + 1
                ? clip.creative.speed.mapToSourceUs(clip.sourceInUs, clip.sourceOutUs, 1.0)
                : clip.creative.speed.mapToSourceUs(clip.sourceInUs, clip.sourceOutUs, fraction);
        return std::clamp<qint64>(mapped, clip.sourceInUs, clip.sourceOutUs - 1);
    }
    const double localFrames = static_cast<double>(timelineFrame - clip.startFrame);
    const qint64 mapped =
        clip.sourceInUs + static_cast<qint64>(std::llround(localFrames / fps_ * 1'000'000.0
                                                           * clip.speed));
    return std::clamp<qint64>(mapped, clip.sourceInUs,
                              clip.sourceInUs + std::max<qint64>(0, span - 1));
}

qint64 Timeline::clipEndFrame(const TimelineClip &clip) const
{
    return clip.startFrame + clipDurationFrames(clip);
}

qint64 Timeline::timeMsToFrame(qint64 ms) const
{
    return std::max<qint64>(0, static_cast<qint64>(std::llround(ms / 1000.0 * fps_)));
}

qint64 Timeline::frameToTimeMs(qint64 frame) const
{
    return static_cast<qint64>(std::llround(frame / fps_ * 1000.0));
}

double Timeline::framesToSeconds(qint64 frames) const
{
    return fps_ > 0.0 ? static_cast<double>(frames) / fps_ : 0.0;
}

QString Timeline::timecode(qint64 frame) const
{
    frame = std::max<qint64>(0, frame);
    const int wholeFps = std::max(1, static_cast<int>(std::llround(fps_)));
    const qint64 totalSeconds = frame / wholeFps;
    const qint64 ff = frame % wholeFps;
    const qint64 ss = totalSeconds % 60;
    const qint64 mm = (totalSeconds / 60) % 60;
    const qint64 hh = totalSeconds / 3600;
    return QStringLiteral("%1:%2:%3:%4")
        .arg(hh, 2, 10, QLatin1Char('0'))
        .arg(mm, 2, 10, QLatin1Char('0'))
        .arg(ss, 2, 10, QLatin1Char('0'))
        .arg(ff, 2, 10, QLatin1Char('0'));
}

QString Timeline::addTrack(const QString &kindKey, const QString &name)
{
    bool ok = false;
    const TrackKind kind = trackKindFromUserKey(kindKey, &ok);
    if (!ok) {
        return {};
    }
    return addTrack(kind, name);
}

QString Timeline::addTrack(TrackKind kind, const QString &name)
{

    beginTransaction();
    TimelineTrack track;
    track.id = makeId();
    track.kind = kind;
    if (name.trimmed().isEmpty()) {
        int number = 1;
        for (const TimelineTrack &existing : tracks_) {
            if (existing.kind == kind) {
                ++number;
            }
        }
        track.name = (kind == TrackKind::Video ? QStringLiteral("Video %1")
                                               : QStringLiteral("Audio %1"))
                         .arg(number);
    } else {
        track.name = name.trimmed();
    }
    track.clips = new TimelineClipModel(this, track.id, this);

    int insertAt = tracks_.size();
    if (kind == TrackKind::Video) {
        insertAt = 0;
    }
    beginInsertRows(QModelIndex(), insertAt, insertAt);
    tracks_.insert(insertAt, track);
    endInsertRows();
    emit countChanged();
    endTransaction(QStringLiteral("Add track"));
    return track.id;
}

bool Timeline::removeTrack(const QString &trackId)
{
    for (int i = 0; i < tracks_.size(); ++i) {
        if (tracks_.at(i).id != trackId) {
            continue;
        }
        if (tracks_.at(i).kind == TrackKind::Audio) {
            int audioCount = 0;
            for (const TimelineTrack &track : tracks_) {
                if (track.kind == TrackKind::Audio) {
                    ++audioCount;
                }
            }
            if (audioCount <= 1) {
                return false;
            }
        } else {
            int videoCount = 0;
            for (const TimelineTrack &track : tracks_) {
                if (track.kind == TrackKind::Video) {
                    ++videoCount;
                }
            }
            if (videoCount <= 1) {
                return false;
            }
        }

        beginTransaction();
        beginRemoveRows(QModelIndex(), i, i);
        TimelineTrack removed = tracks_.takeAt(i);
        endRemoveRows();
        if (removed.clips) {
            removed.clips->deleteLater();
        }
        emit countChanged();
        endTransaction(QStringLiteral("Remove track"));
        return true;
    }
    return false;
}

bool Timeline::setTrackVisible(const QString &trackId, bool visible)
{
    for (TimelineTrack &track : tracks_) {
        if (track.id != trackId || track.visible == visible) {
            continue;
        }
        beginTransaction();
        track.visible = visible;
        const int row = static_cast<int>(&track - tracks_.data());
        emit dataChanged(index(row), index(row), {TrackVisibleRole});
        emit trackPropertiesChanged(trackId);
        endTransaction(visible ? QStringLiteral("Show track") : QStringLiteral("Hide track"));
        return true;
    }
    return false;
}

bool Timeline::setTrackMuted(const QString &trackId, bool muted)
{
    for (TimelineTrack &track : tracks_) {
        if (track.id != trackId || track.muted == muted) {
            continue;
        }
        beginTransaction();
        track.muted = muted;
        const int row = static_cast<int>(&track - tracks_.data());
        emit dataChanged(index(row), index(row), {TrackMutedRole});
        emit trackPropertiesChanged(trackId);
        endTransaction(muted ? QStringLiteral("Mute track") : QStringLiteral("Unmute track"));
        return true;
    }
    return false;
}

bool Timeline::setTrackLocked(const QString &trackId, bool locked)
{
    for (TimelineTrack &track : tracks_) {
        if (track.id != trackId || track.locked == locked) {
            continue;
        }
        beginTransaction();
        track.locked = locked;
        const int row = static_cast<int>(&track - tracks_.data());
        emit dataChanged(index(row), index(row), {TrackLockedRole});
        emit trackPropertiesChanged(trackId);
        endTransaction(locked ? QStringLiteral("Lock track") : QStringLiteral("Unlock track"));
        return true;
    }
    return false;
}

bool Timeline::renameTrack(const QString &trackId, const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    for (TimelineTrack &track : tracks_) {
        if (track.id != trackId || track.name == trimmed) {
            continue;
        }
        beginTransaction();
        track.name = trimmed;
        const int row = static_cast<int>(&track - tracks_.data());
        emit dataChanged(index(row), index(row), {TrackNameRole});
        endTransaction(QStringLiteral("Rename track"));
        return true;
    }
    return false;
}

qint64 Timeline::assetDurationUs(const QString &assetId) const
{
    if (!mediaBin_) {
        return -1;
    }
    const auto asset = mediaBin_->assetById(assetId);
    if (!asset.has_value()) {
        return -1;
    }
    if (asset->durationMs > 0) {
        return asset->durationMs * 1000;
    }
    if (asset->type == MediaType::Image) {
        return kDefaultImageDurationUs;
    }
    return -1;
}

TimelineClip Timeline::makeClip(const QString &assetId, qint64 startFrame, qint64 sourceInUs,
                                qint64 sourceOutUs, double speed, double volume)
{
    TimelineClip clip;
    clip.id = makeId();
    clip.assetId = assetId;
    clip.startFrame = std::max<qint64>(0, startFrame);
    clip.sourceInUs = std::max<qint64>(0, sourceInUs);
    clip.sourceOutUs = std::max(clip.sourceInUs + 1, sourceOutUs);
    clip.speed = std::clamp(speed, kMinimumSpeed, kMaximumSpeed);
    clip.volume = std::clamp(volume, 0.0, kMaximumVolume);
    return clip;
}

QString Timeline::addClip(const QString &assetId, const QString &trackId, qint64 startFrame)
{
    if (!mediaBin_) {
        return {};
    }
    const auto asset = mediaBin_->assetById(assetId);
    const auto track = trackById(trackId);
    if (!asset.has_value() || !track.has_value() || track->locked) {
        return {};
    }
    const bool audioAsset = asset->type == MediaType::Audio;
    if ((track->kind == TrackKind::Audio) != audioAsset) {
        return {};
    }
    const qint64 durationUs = assetDurationUs(assetId);
    if (durationUs <= 0) {
        return {};
    }
    return addClipRange(assetId, trackId, startFrame, 0, durationUs);
}

QString Timeline::addClipRange(const QString &assetId, const QString &trackId, qint64 startFrame,
                               qint64 sourceInUs, qint64 sourceOutUs, double speed, double volume)
{
    const auto track = trackById(trackId);
    if (!mediaBin_ || !track.has_value() || track->locked
        || !mediaBin_->assetById(assetId).has_value()) {
        return {};
    }
    if (startFrame < 0 || sourceInUs < 0 || sourceOutUs <= sourceInUs
        || speed < kMinimumSpeed || speed > kMaximumSpeed || volume < 0.0
        || volume > kMaximumVolume) {
        return {};
    }
    const auto asset = mediaBin_->assetById(assetId);
    const bool audioAsset = asset->type == MediaType::Audio;
    if ((track->kind == TrackKind::Audio) != audioAsset) {
        return {};
    }
    qint64 clampedOut = sourceOutUs;
    const qint64 assetUs = assetDurationUs(assetId);
    // Stills have no intrinsic duration; every other medium is bounded by its
    // decoded source length regardless of playback speed.
    if (assetUs > 0 && asset->type != MediaType::Image) {
        clampedOut = std::min(clampedOut, assetUs);
    }
    if (clampedOut <= sourceInUs) {
        return {};
    }

    beginTransaction();
    TimelineClip clip = makeClip(assetId, startFrame, sourceInUs, clampedOut, speed, volume);
    TimelineClipModel *model = clipsForTrack(trackId);
    model->insertClip(clip);
    emit clipCountChanged();
    emit durationChanged();
    endTransaction(QStringLiteral("Add clip"));
    return clip.id;
}

bool Timeline::moveClipInternal(const QString &clipId, const QString &targetTrackId,
                                qint64 deltaFrames)
{
    QString sourceTrackId;
    const auto clipValue = clipById(clipId, &sourceTrackId);
    if (!clipValue.has_value()) {
        return false;
    }
    TimelineClipModel *source = clipsForTrack(sourceTrackId);
    TimelineClipModel *target = clipsForTrack(targetTrackId);
    if (!source || !target) {
        return false;
    }
    TimelineClip clip = *clipValue;
    clip.startFrame = std::max<qint64>(0, clip.startFrame + deltaFrames);
    if (source == target) {
        *source->clip(clipId) = clip;
        source->refreshClip(clipId);
        return true;
    }
    source->removeClip(clipId);
    target->insertClip(clip);
    return true;
}

bool Timeline::moveClips(const QStringList &clipIds, const QString &anchorClipId,
                         const QString &targetTrackId, qint64 deltaFrames)
{
    if (clipIds.isEmpty()) {
        return false;
    }
    QString anchorTrackId;
    const auto anchorClip = clipById(anchorClipId, &anchorTrackId);
    const auto anchorTrack = trackById(anchorTrackId);
    const auto targetTrack = trackById(targetTrackId);
    if (!anchorClip.has_value() || !anchorTrack.has_value() || !targetTrack.has_value()) {
        return false;
    }
    if (anchorTrack->locked || targetTrack->locked) {
        return false;
    }

    const auto trackIndex = [this](const QString &id) {
        for (int i = 0; i < tracks_.size(); ++i) {
            if (tracks_.at(i).id == id) {
                return i;
            }
        }
        return -1;
    };
    const int anchorSourceIndex = trackIndex(anchorTrackId);
    const int anchorTargetIndex = trackIndex(targetTrackId);
    const int shift = anchorTargetIndex - anchorSourceIndex;

    qint64 minimumStart = std::numeric_limits<qint64>::max();
    struct Move {
        QString clipId;
        QString sourceTrackId;
        QString targetTrackId;
        qint64 delta;
    };
    QList<Move> moves;

    for (const QString &clipId : clipIds) {
        QString sourceTrackId;
        const auto clip = clipById(clipId, &sourceTrackId);
        if (!clip.has_value()) {
            return false;
        }
        const int sourceIndex = trackIndex(sourceTrackId);
        const int targetIndex = sourceIndex + shift;
        if (sourceIndex < 0 || targetIndex < 0 || targetIndex >= tracks_.size()) {
            return false;
        }
        const TimelineTrack &source = tracks_.at(sourceIndex);
        const TimelineTrack &target = tracks_.at(targetIndex);
        if (source.locked || target.locked || source.kind != target.kind) {
            return false;
        }
        const qint64 signedDelta = deltaFrames;
        minimumStart = std::min(minimumStart, clip->startFrame);
        moves.append({clipId, sourceTrackId, tracks_.at(targetIndex).id, signedDelta});
    }
    if (minimumStart == std::numeric_limits<qint64>::max()) {
        return false;
    }
    if (minimumStart + deltaFrames < 0) {
        deltaFrames = -minimumStart;
    }

    beginTransaction();
    for (Move &move : moves) {
        move.delta = deltaFrames;
        moveClipInternal(move.clipId, move.targetTrackId, move.delta);
    }
    emit durationChanged();
    notifyClipsChanged();
    endTransaction(QStringLiteral("Move clip%1").arg(clipIds.size() == 1 ? QString() : QStringLiteral("s")));
    return true;
}

bool Timeline::trimClipStart(const QString &clipId, qint64 newStartFrame)
{
    QString trackId;
    const auto clipValue = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clipValue.has_value() || !track.has_value() || track->locked) {
        return false;
    }
    TimelineClip clip = *clipValue;
    const qint64 end = clipEndFrame(clip);
    const qint64 minFrames = minimumClipFrames();
    if (end - newStartFrame < minFrames) {
        return false;
    }
    // Cannot expose source material before the asset's beginning.
    const qint64 maxLeftFrames = framesForSourceUs(clip.sourceOutUs, clip.speed);
    const qint64 earliestStart = std::max<qint64>(0, end - maxLeftFrames);
    newStartFrame = std::max(newStartFrame, earliestStart);
    newStartFrame = std::min(newStartFrame, end - minFrames);
    if (newStartFrame == clip.startFrame) {
        return true;
    }

    const qint64 duration = end - newStartFrame;
    const qint64 newSourceIn = clip.sourceOutUs - sourceUsForFrames(duration, clip.speed);
    if (newSourceIn < 0) {
        return false;
    }
    beginTransaction();
    clip.startFrame = newStartFrame;
    clip.sourceInUs = newSourceIn;
    TimelineClipModel *model = clipsForTrack(trackId);
    *model->clip(clipId) = clip;
    model->refreshClip(clipId);
    emit durationChanged();
    endTransaction(QStringLiteral("Trim clip"));
    return true;
}

bool Timeline::trimClipEnd(const QString &clipId, qint64 newEndFrame)
{
    QString trackId;
    const auto clipValue = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clipValue.has_value() || !track.has_value() || track->locked) {
        return false;
    }
    TimelineClip clip = *clipValue;
    const qint64 minFrames = minimumClipFrames();
    if (newEndFrame - clip.startFrame < minFrames) {
        return false;
    }
    // The source range must always stay inside the file, at every speed.
    // Stills have no intrinsic length, so they can be extended freely.
    const auto asset = mediaBin_->assetById(clip.assetId);
    const bool still = asset.has_value() && asset->type == MediaType::Image;
    const qint64 assetUs = assetDurationUs(clip.assetId);
    if (assetUs > 0 && !still) {
        const qint64 maxSourceUs = std::max(assetUs, clip.sourceInUs);
        const qint64 maxEndFrame =
            clip.startFrame + framesForSourceUs(maxSourceUs - clip.sourceInUs, clip.speed);
        newEndFrame = std::min(newEndFrame, maxEndFrame);
    }
    if (newEndFrame == clipEndFrame(clip)) {
        return true;
    }
    if (newEndFrame - clip.startFrame < minFrames) {
        return false;
    }

    const qint64 newSourceOut = clip.sourceInUs + sourceUsForFrames(newEndFrame - clip.startFrame,
                                                                   clip.speed);
    if (newSourceOut <= clip.sourceInUs) {
        return false;
    }
    beginTransaction();
    clip.sourceOutUs = newSourceOut;
    TimelineClipModel *model = clipsForTrack(trackId);
    *model->clip(clipId) = clip;
    model->refreshClip(clipId);
    emit durationChanged();
    endTransaction(QStringLiteral("Trim clip"));
    return true;
}

QStringList Timeline::splitClips(const QStringList &clipIds, qint64 frame)
{
    if (clipIds.isEmpty()) {
        return {};
    }
    QSet<QString> seen;
    struct Split {
        QString clipId;
        QString trackId;
        TimelineClip left;
        TimelineClip right;
    };
    QList<Split> splits;

    for (const QString &clipId : clipIds) {
        if (seen.contains(clipId)) {
            continue;
        }
        seen.insert(clipId);
        QString trackId;
        const auto clipValue = clipById(clipId, &trackId);
        const auto track = trackById(trackId);
        if (!clipValue.has_value() || !track.has_value() || track->locked) {
            return {};
        }
        const TimelineClip &clip = *clipValue;
        const qint64 end = clipEndFrame(clip);
        if (frame <= clip.startFrame || frame >= end) {
            continue;
        }
        const qint64 leftSourceUs =
            clip.sourceInUs + sourceUsForFrames(frame - clip.startFrame, clip.speed);
        if (leftSourceUs <= clip.sourceInUs || leftSourceUs >= clip.sourceOutUs) {
            continue;
        }
        Split split;
        split.clipId = clipId;
        split.trackId = trackId;
        split.left = clip;
        split.left.sourceOutUs = leftSourceUs;
        split.right = clip;
        split.right.id = makeId();
        split.right.startFrame = frame;
        split.right.sourceInUs = leftSourceUs;
        splits.append(split);
    }

    if (splits.isEmpty()) {
        return {};
    }

    beginTransaction();
    QStringList newIds;
    for (const Split &split : splits) {
        TimelineClipModel *model = clipsForTrack(split.trackId);
        *model->clip(split.clipId) = split.left;
        model->refreshClip(split.clipId);
        model->insertClip(split.right);
        newIds.append(split.right.id);
    }
    emit clipCountChanged();
    emit durationChanged();
    endTransaction(QStringLiteral("Split clip%1").arg(splits.size() == 1 ? QString() : QStringLiteral("s")));
    return newIds;
}

QStringList Timeline::duplicateClips(const QStringList &clipIds)
{
    QStringList newIds;
    QList<QPair<QString, TimelineClip>> duplicates;
    for (const QString &clipId : clipIds) {
        QString trackId;
        const auto clipValue = clipById(clipId, &trackId);
        const auto track = trackById(trackId);
        if (!clipValue.has_value() || !track.has_value() || track->locked) {
            return {};
        }
        TimelineClip copy = *clipValue;
        copy.id = makeId();
        copy.startFrame = clipEndFrame(*clipValue);
        duplicates.append({trackId, copy});
    }
    if (duplicates.isEmpty()) {
        return {};
    }

    beginTransaction();
    for (const auto &[trackId, copy] : duplicates) {
        clipsForTrack(trackId)->insertClip(copy);
        newIds.append(copy.id);
    }
    emit clipCountChanged();
    emit durationChanged();
    endTransaction(QStringLiteral("Duplicate clip%1").arg(clipIds.size() == 1 ? QString() : QStringLiteral("s")));
    return newIds;
}

bool Timeline::removeClips(const QStringList &clipIds)
{
    if (clipIds.isEmpty()) {
        return false;
    }
    struct Removal {
        QString clipId;
        QString trackId;
    };
    QList<Removal> removals;
    for (const QString &clipId : clipIds) {
        QString trackId;
        if (!clipById(clipId, &trackId).has_value()) {
            return false;
        }
        const auto track = trackById(trackId);
        if (!track.has_value() || track->locked) {
            return false;
        }
        removals.append({clipId, trackId});
    }

    beginTransaction();
    for (const Removal &removal : removals) {
        clipsForTrack(removal.trackId)->removeClip(removal.clipId);
    }
    emit clipCountChanged();
    emit durationChanged();
    endTransaction(QStringLiteral("Delete clip%1").arg(removals.size() == 1 ? QString() : QStringLiteral("s")));
    return true;
}

bool Timeline::removeClipsRipple(const QStringList &clipIds)
{
    if (clipIds.isEmpty()) {
        return false;
    }

    struct TrackRipple {
        QString trackId;
        QList<qint64> removedStartFrames;
        QList<qint64> removedDurations;
        QStringList removeIds;
    };
    QHash<QString, TrackRipple> ripples;
    for (const QString &clipId : clipIds) {
        QString trackId;
        const auto clip = clipById(clipId, &trackId);
        const auto track = trackById(trackId);
        if (!clip.has_value() || !track.has_value() || track->locked) {
            return false;
        }
        TrackRipple &ripple = ripples[trackId];
        ripple.trackId = trackId;
        ripple.removedStartFrames.append(clip->startFrame);
        ripple.removedDurations.append(clipDurationFrames(*clip));
        ripple.removeIds.append(clipId);
    }
    if (ripples.isEmpty()) {
        return false;
    }

    beginTransaction();
    for (TrackRipple &ripple : ripples) {
        TimelineClipModel *model = clipsForTrack(ripple.trackId);
        if (!model) {
            continue;
        }
        for (const QString &clipId : ripple.removeIds) {
            model->removeClip(clipId);
        }
        QList<TimelineClip> &remaining = model->clips();
        for (TimelineClip &clip : remaining) {
            qint64 shift = 0;
            for (int i = 0; i < ripple.removedStartFrames.size(); ++i) {
                if (ripple.removedStartFrames.at(i) < clip.startFrame) {
                    shift += ripple.removedDurations.at(i);
                }
            }
            if (shift > 0) {
                clip.startFrame = std::max<qint64>(0, clip.startFrame - shift);
            }
        }
        model->refreshAssetRoles();
    }
    emit clipCountChanged();
    emit durationChanged();
    notifyClipsChanged();
    endTransaction(QStringLiteral("Ripple delete clip%1")
                       .arg(clipIds.size() == 1 ? QString() : QStringLiteral("s")));
    return true;
}

bool Timeline::setClipVolume(const QString &clipId, double volume)
{
    if (volume < 0.0 || volume > kMaximumVolume) {
        return false;
    }
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clip.has_value() || !track.has_value() || track->locked
        || qFuzzyCompare(clip->volume, volume)) {
        return false;
    }
    beginTransaction();
    TimelineClipModel *model = clipsForTrack(trackId);
    model->clip(clipId)->volume = volume;
    model->refreshClip(clipId);
    endTransaction(QStringLiteral("Change clip volume"));
    return true;
}

bool Timeline::setClipFade(const QString &clipId, double fadeInSeconds,
                           double fadeOutSeconds)
{
    fadeInSeconds = std::clamp(fadeInSeconds, 0.0, 10.0);
    fadeOutSeconds = std::clamp(fadeOutSeconds, 0.0, 10.0);
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clip.has_value() || !track.has_value() || track->locked) {
        return false;
    }
    if (qFuzzyCompare(clip->fadeInSeconds + 1.0, fadeInSeconds + 1.0)
        && qFuzzyCompare(clip->fadeOutSeconds + 1.0, fadeOutSeconds + 1.0)) {
        return false;
    }
    beginTransaction();
    TimelineClipModel *model = clipsForTrack(trackId);
    model->clip(clipId)->fadeInSeconds = fadeInSeconds;
    model->clip(clipId)->fadeOutSeconds = fadeOutSeconds;
    model->refreshClip(clipId);
    endTransaction(QStringLiteral("Change audio fade"));
    return true;
}

bool Timeline::setClipNoiseReduction(const QString &clipId, double amount)
{
    amount = std::clamp(amount, 0.0, 1.0);
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clip.has_value() || !track.has_value() || track->locked
        || qFuzzyCompare(clip->noiseReduction + 1.0, amount + 1.0)) {
        return false;
    }
    beginTransaction();
    TimelineClipModel *model = clipsForTrack(trackId);
    model->clip(clipId)->noiseReduction = amount;
    model->refreshClip(clipId);
    endTransaction(amount > 0.0 ? QStringLiteral("Reduce audio noise")
                                : QStringLiteral("Disable noise reduction"));
    return true;
}

bool Timeline::setClipSpeed(const QString &clipId, double speed)
{
    if (speed < kMinimumSpeed || speed > kMaximumSpeed) {
        return false;
    }
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clip.has_value() || !track.has_value() || track->locked
        || qFuzzyCompare(clip->speed, speed)) {
        return false;
    }
    beginTransaction();
    TimelineClipModel *model = clipsForTrack(trackId);
    model->clip(clipId)->speed = speed;
    model->refreshClip(clipId);
    emit durationChanged();
    endTransaction(QStringLiteral("Change clip speed"));
    return true;
}

bool Timeline::setClipEnabled(const QString &clipId, bool enabled)
{
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clip.has_value() || !track.has_value() || track->locked || clip->enabled == enabled) {
        return false;
    }
    beginTransaction();
    TimelineClipModel *model = clipsForTrack(trackId);
    model->clip(clipId)->enabled = enabled;
    model->refreshClip(clipId);
    endTransaction(enabled ? QStringLiteral("Enable clip") : QStringLiteral("Disable clip"));
    return true;
}

bool Timeline::setClipCreative(const QString &clipId, const CreativeClip &creative,
                               const QString &commandText)
{
    QString trackId;
    const auto clip = clipById(clipId, &trackId);
    const auto track = trackById(trackId);
    if (!clip.has_value() || !track.has_value() || track->locked) {
        return false;
    }
    const QJsonObject before = clip->creative.toJson();
    const QJsonObject after = creative.toJson();
    if (before == after) {
        return true;
    }
    beginTransaction();
    TimelineClipModel *model = clipsForTrack(trackId);
    TimelineClip *target = model->clip(clipId);
    target->creative = creative;
    model->refreshClip(clipId);
    emit durationChanged();
    endTransaction(commandText.isEmpty() ? QStringLiteral("Edit clip") : commandText);
    return true;
}

qint64 Timeline::minimumClipFrames() const
{
    return 1;
}

qint64 Timeline::snapFrame(qint64 frame, qint64 thresholdFrames,
                           const QStringList &excludeClipIds) const
{
    if (thresholdFrames <= 0) {
        return frame;
    }
    QSet<QString> excluded;
    for (const QString &id : excludeClipIds) {
        excluded.insert(id);
    }
    qint64 best = frame;
    qint64 bestDistance = thresholdFrames + 1;
    auto consider = [&](qint64 candidate) {
        const qint64 distance = std::llabs(candidate - frame);
        if (distance <= thresholdFrames && distance < bestDistance) {
            best = candidate;
            bestDistance = distance;
        }
    };
    consider(0);
    consider(playheadFrame_);
    for (const qint64 beat : beatSnapFrames_) {
        consider(beat);
    }
    for (const TimelineClip &clip : allClips()) {
        if (excluded.contains(clip.id)) {
            continue;
        }
        consider(clip.startFrame);
        consider(clipEndFrame(clip));
    }
    return best;
}

void Timeline::setBeatSnapFrames(const QVector<qint64> &frames)
{
    beatSnapFrames_ = frames;
    std::sort(beatSnapFrames_.begin(), beatSnapFrames_.end());
    beatSnapFrames_.erase(std::unique(beatSnapFrames_.begin(), beatSnapFrames_.end()),
                          beatSnapFrames_.end());
}

QJsonObject Timeline::documentJson() const
{
    QJsonArray tracks;
    for (const TimelineTrack &track : tracks_) {
        QJsonObject trackJson = track.extraFields;
        trackJson.insert(QStringLiteral("id"), track.id);
        trackJson.insert(QStringLiteral("name"), track.name);
        trackJson.insert(QStringLiteral("kind"), trackKindKey(track.kind));
        trackJson.insert(QStringLiteral("visible"), track.visible);
        trackJson.insert(QStringLiteral("muted"), track.muted);
        trackJson.insert(QStringLiteral("locked"), track.locked);
        QJsonArray clips;
        if (track.clips) {
            for (const TimelineClip &clip : track.clips->clips()) {
                clips.append(clipJson(clip));
            }
        }
        trackJson.insert(QStringLiteral("clips"), clips);
        tracks.append(trackJson);
    }
    return QJsonObject{{QStringLiteral("tracks"), tracks}};
}

QJsonObject Timeline::toJson() const
{
    QJsonObject json = extraFields_;
    const QJsonObject document = documentJson();
    for (auto it = document.constBegin(); it != document.constEnd(); ++it) {
        json.insert(it.key(), it.value());
    }
    json.insert(QStringLiteral("version"), kTimelineFormatVersion);
    json.insert(QStringLiteral("playheadFrame"), playheadFrame_);
    json.insert(QStringLiteral("view"),
                QJsonObject{{QStringLiteral("pixelsPerSecond"), viewZoom_},
                            {QStringLiteral("scrollX"), viewScrollX_}});
    return json;
}

bool Timeline::fromJson(const QJsonObject &json, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    static const QSet<QString> knownTimelineKeys = {
        QStringLiteral("version"), QStringLiteral("playheadFrame"),
        QStringLiteral("view"), QStringLiteral("tracks"),
    };
    extraFields_ = QJsonObject();
    for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
        if (!knownTimelineKeys.contains(it.key())) {
            extraFields_.insert(it.key(), it.value());
        }
    }

    const int version = json.value(QStringLiteral("version")).toInt(kTimelineFormatVersion);
    if (version > kTimelineFormatVersion) {
        return fail(QStringLiteral("The project timeline was written by a newer version of "
                                   "Veyra Studio."));
    }
    if (version < 2) {
        // Version 1 stored an opaque, empty timeline container. Migrate it to
        // the default track stack and keep only the view state.
        beginResetModel();
        for (TimelineTrack &track : tracks_) {
            if (track.clips) {
                delete track.clips;
            }
        }
        tracks_.clear();
        buildDefaultTracks();
        endResetModel();
        const double zoom =
            json.value(QStringLiteral("view")).toObject().value(QStringLiteral("pixelsPerSecond"))
                .toDouble(viewZoom_);
        setViewZoom(zoom);
        emit countChanged();
        emit clipCountChanged();
        emit durationChanged();
        return true;
    }

    const QJsonValue tracksValue = json.value(QStringLiteral("tracks"));
    if (!tracksValue.isArray()) {
        return fail(QStringLiteral("The timeline is malformed: tracks must be an array."));
    }

    QList<TimelineTrack> parsed;
    QSet<QString> trackIds;
    QSet<QString> clipIds;
    for (const QJsonValue &trackValue : tracksValue.toArray()) {
        if (!trackValue.isObject()) {
            return fail(QStringLiteral("A timeline track is not an object."));
        }
        const QJsonObject trackJson = trackValue.toObject();
        const QString id = trackJson.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || QUuid::fromString(id).isNull() || trackIds.contains(id)) {
            return fail(QStringLiteral("A timeline track has a missing or duplicate identifier."));
        }
        trackIds.insert(id);

        bool kindOk = false;
        const TrackKind kind =
            trackKindFromKey(trackJson.value(QStringLiteral("kind")).toString(), &kindOk);
        if (!kindOk) {
            return fail(QStringLiteral("A timeline track has an invalid kind."));
        }
        const QString name = trackJson.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty()) {
            return fail(QStringLiteral("A timeline track has no name."));
        }

        TimelineTrack track;
        track.id = id;
        track.name = name;
        track.kind = kind;
        track.visible = trackJson.value(QStringLiteral("visible")).toBool(true);
        track.muted = trackJson.value(QStringLiteral("muted")).toBool(false);
        track.locked = trackJson.value(QStringLiteral("locked")).toBool(false);
        track.clips = new TimelineClipModel(this, id, this);

        static const QSet<QString> knownTrackKeys = {
            QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("kind"),
            QStringLiteral("visible"), QStringLiteral("muted"), QStringLiteral("locked"),
            QStringLiteral("clips"),
        };
        for (auto it = trackJson.constBegin(); it != trackJson.constEnd(); ++it) {
            if (!knownTrackKeys.contains(it.key())) {
                track.extraFields.insert(it.key(), it.value());
            }
        }

        const QJsonValue clipsValue = trackJson.value(QStringLiteral("clips"));
        if (!clipsValue.isUndefined() && !clipsValue.isArray()) {
            return fail(QStringLiteral("A timeline track has malformed clips."));
        }
        for (const QJsonValue &clipValue : clipsValue.toArray()) {
            if (!clipValue.isObject()) {
                return fail(QStringLiteral("A timeline clip is not an object."));
            }
            const QJsonObject clipJsonValue = clipValue.toObject();
            TimelineClip clip;
            clip.id = clipJsonValue.value(QStringLiteral("id")).toString();
            clip.assetId = clipJsonValue.value(QStringLiteral("assetId")).toString();
            clip.startFrame =
                static_cast<qint64>(clipJsonValue.value(QStringLiteral("startFrame")).toDouble(-1));
            clip.sourceInUs =
                static_cast<qint64>(clipJsonValue.value(QStringLiteral("sourceInUs")).toDouble(-1));
            clip.sourceOutUs =
                static_cast<qint64>(clipJsonValue.value(QStringLiteral("sourceOutUs")).toDouble(-1));
            clip.speed = clipJsonValue.value(QStringLiteral("speed")).toDouble(1.0);
            clip.volume = clipJsonValue.value(QStringLiteral("volume")).toDouble(1.0);
            clip.fadeInSeconds =
                clipJsonValue.value(QStringLiteral("fadeInSeconds")).toDouble(0.0);
            clip.fadeOutSeconds =
                clipJsonValue.value(QStringLiteral("fadeOutSeconds")).toDouble(0.0);
            clip.noiseReduction =
                clipJsonValue.value(QStringLiteral("noiseReduction")).toDouble(0.0);
            clip.enabled = clipJsonValue.value(QStringLiteral("enabled")).toBool(true);
            clip.creative = CreativeClip::fromJson(
                clipJsonValue.value(QStringLiteral("creative")).toObject());

            if (clip.id.isEmpty() || QUuid::fromString(clip.id).isNull()
                || clipIds.contains(clip.id)) {
                return fail(QStringLiteral("A timeline clip has a missing or duplicate identifier."));
            }
            clipIds.insert(clip.id);
            if (clip.assetId.isEmpty()) {
                return fail(QStringLiteral("A timeline clip has no media reference."));
            }
            if (clip.startFrame < 0 || clip.sourceInUs < 0
                || clip.sourceOutUs <= clip.sourceInUs) {
                return fail(QStringLiteral("A timeline clip has an invalid source range."));
            }
            if (clip.speed < kMinimumSpeed || clip.speed > kMaximumSpeed) {
                return fail(QStringLiteral("A timeline clip has an invalid playback speed."));
            }
            if (clip.volume < 0.0 || clip.volume > kMaximumVolume) {
                return fail(QStringLiteral("A timeline clip has an invalid volume."));
            }

            static const QSet<QString> knownClipKeys = {
                QStringLiteral("id"),        QStringLiteral("assetId"),
                QStringLiteral("startFrame"), QStringLiteral("sourceInUs"),
                QStringLiteral("sourceOutUs"), QStringLiteral("speed"),
                QStringLiteral("volume"),    QStringLiteral("enabled"),
                QStringLiteral("fadeInSeconds"), QStringLiteral("fadeOutSeconds"),
                QStringLiteral("noiseReduction"), QStringLiteral("creative"),
            };
            for (auto it = clipJsonValue.constBegin(); it != clipJsonValue.constEnd(); ++it) {
                if (!knownClipKeys.contains(it.key())) {
                    clip.extraFields.insert(it.key(), it.value());
                }
            }
            track.clips->insertClip(clip);
        }
        parsed.append(track);
    }

    if (parsed.isEmpty()) {
        return fail(QStringLiteral("The timeline contains no tracks."));
    }

    beginResetModel();
    for (TimelineTrack &track : tracks_) {
        if (track.clips) {
            delete track.clips;
        }
    }
    tracks_ = parsed;
    endResetModel();

    const QJsonObject view = json.value(QStringLiteral("view")).toObject();
    viewZoom_ = std::clamp(view.value(QStringLiteral("pixelsPerSecond")).toDouble(viewZoom_), 8.0,
                           1200.0);
    viewScrollX_ = std::max(0.0, view.value(QStringLiteral("scrollX")).toDouble(0.0));
    playheadFrame_ =
        std::max<qint64>(0, static_cast<qint64>(json.value(QStringLiteral("playheadFrame")).toDouble(0)));

    emit countChanged();
    emit clipCountChanged();
    emit durationChanged();
    emit viewChanged();
    emit playheadFrameChanged();
    emit clipsChanged();
    ++revision_;
    emit changed();
    return true;
}

void Timeline::beginTransaction()
{
    if (transaction_.active) {
        return;
    }
    transaction_.before = documentJson();
    transaction_.active = true;
}

bool Timeline::endTransaction(const QString &text)
{
    if (!transaction_.active) {
        return false;
    }
    const QJsonObject after = documentJson();
    transaction_.active = false;
    if (after == transaction_.before) {
        return false;
    }
    undoStack_->push(new TimelineSnapshotCommand(this, transaction_.before, after, text));
    ++revision_;
    emit changed();
    emit undoStateChanged();
    notifyClipsChanged();
    emit clipCountChanged();
    return true;
}

void Timeline::restoreDocument(const QJsonObject &json)
{
    restoring_ = true;
    QJsonObject snapshot = json;
    snapshot.insert(QStringLiteral("version"), kTimelineFormatVersion);

    beginResetModel();
    for (TimelineTrack &track : tracks_) {
        if (track.clips) {
            delete track.clips;
        }
    }
    tracks_.clear();

    QList<TimelineTrack> parsed;
    QSet<QString> clipIds;
    for (const QJsonValue &trackValue : snapshot.value(QStringLiteral("tracks")).toArray()) {
        const QJsonObject trackJson = trackValue.toObject();
        TimelineTrack track;
        track.id = trackJson.value(QStringLiteral("id")).toString();
        track.name = trackJson.value(QStringLiteral("name")).toString();
        bool kindOk = false;
        track.kind = trackKindFromKey(trackJson.value(QStringLiteral("kind")).toString(), &kindOk);
        track.visible = trackJson.value(QStringLiteral("visible")).toBool(true);
        track.muted = trackJson.value(QStringLiteral("muted")).toBool(false);
        track.locked = trackJson.value(QStringLiteral("locked")).toBool(false);
        track.clips = new TimelineClipModel(this, track.id, this);

        static const QSet<QString> knownTrackKeys = {
            QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("kind"),
            QStringLiteral("visible"), QStringLiteral("muted"), QStringLiteral("locked"),
            QStringLiteral("clips"),
        };
        for (auto it = trackJson.constBegin(); it != trackJson.constEnd(); ++it) {
            if (!knownTrackKeys.contains(it.key())) {
                track.extraFields.insert(it.key(), it.value());
            }
        }

        for (const QJsonValue &clipValue : trackJson.value(QStringLiteral("clips")).toArray()) {
            const QJsonObject clipJsonValue = clipValue.toObject();
            TimelineClip clip;
            clip.id = clipJsonValue.value(QStringLiteral("id")).toString();
            clip.assetId = clipJsonValue.value(QStringLiteral("assetId")).toString();
            clip.startFrame =
                static_cast<qint64>(clipJsonValue.value(QStringLiteral("startFrame")).toDouble(0));
            clip.sourceInUs =
                static_cast<qint64>(clipJsonValue.value(QStringLiteral("sourceInUs")).toDouble(0));
            clip.sourceOutUs =
                static_cast<qint64>(clipJsonValue.value(QStringLiteral("sourceOutUs")).toDouble(0));
            clip.speed = clipJsonValue.value(QStringLiteral("speed")).toDouble(1.0);
            clip.volume = clipJsonValue.value(QStringLiteral("volume")).toDouble(1.0);
            clip.fadeInSeconds =
                clipJsonValue.value(QStringLiteral("fadeInSeconds")).toDouble(0.0);
            clip.fadeOutSeconds =
                clipJsonValue.value(QStringLiteral("fadeOutSeconds")).toDouble(0.0);
            clip.noiseReduction =
                clipJsonValue.value(QStringLiteral("noiseReduction")).toDouble(0.0);
            clip.enabled = clipJsonValue.value(QStringLiteral("enabled")).toBool(true);
            clip.creative = CreativeClip::fromJson(
                clipJsonValue.value(QStringLiteral("creative")).toObject());

            static const QSet<QString> knownClipKeys = {
                QStringLiteral("id"),        QStringLiteral("assetId"),
                QStringLiteral("startFrame"), QStringLiteral("sourceInUs"),
                QStringLiteral("sourceOutUs"), QStringLiteral("speed"),
                QStringLiteral("volume"),    QStringLiteral("enabled"),
                QStringLiteral("fadeInSeconds"), QStringLiteral("fadeOutSeconds"),
                QStringLiteral("noiseReduction"), QStringLiteral("creative"),
            };
            for (auto it = clipJsonValue.constBegin(); it != clipJsonValue.constEnd(); ++it) {
                if (!knownClipKeys.contains(it.key())) {
                    clip.extraFields.insert(it.key(), it.value());
                }
            }

            if (clipIds.contains(clip.id)) {
                continue;
            }
            clipIds.insert(clip.id);
            track.clips->insertClip(clip);
        }
        parsed.append(track);
    }
    tracks_ = parsed;
    endResetModel();
    restoring_ = false;

    ++revision_;
    emit countChanged();
    emit clipCountChanged();
    emit durationChanged();
    emit clipsChanged();
    emit changed();
    emit undoStateChanged();
}

void Timeline::undo()
{
    undoStack_->undo();
}

void Timeline::redo()
{
    undoStack_->redo();
}

void Timeline::clearUndoHistory()
{
    undoStack_->clear();
}

void Timeline::notifyClipsChanged()
{
    emit clipsChanged();
}

} // namespace Veyra
