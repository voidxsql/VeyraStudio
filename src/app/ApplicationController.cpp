#include "ApplicationController.h"

#include "core/MediaAsset.h"
#include "core/Project.h"
#include "core/ProjectSettings.h"
#include "core/Version.h"
#include "creative/BeatAnalyzer.h"
#include "creative/CreativePresets.h"
#include "creative/EffectRegistry.h"
#include "creative/TextRenderer.h"
#include "creative/TransitionProcessor.h"
#include "infrastructure/ffmpeg/FFmpegProbe.h"
#include "models/MediaBinModel.h"
#include "models/MediaFilterModel.h"
#include "models/RecentProjectsModel.h"
#include "services/MediaProbeService.h"
#include "services/ProjectService.h"
#include "services/SettingsService.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QMetaType>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>
#include <QtGlobal>

#include <algorithm>

namespace Veyra {

namespace {

/// The track an "insert/append at playhead" action should use. Video tracks
/// are stacked top-down, so the bottom-most one is the base video track
/// (Video 1); audio tracks grow downwards, so the first one is the base audio
/// track. This avoids dropping media on the Overlay track by accident.
const TimelineTrack *preferredTrackFor(const Timeline *timeline, TrackKind kind)
{
    if (!timeline) {
        return nullptr;
    }
    const auto &tracks = timeline->tracks();
    auto usable = [kind](const TimelineTrack &track) {
        return track.kind == kind && !track.locked;
    };
    if (kind == TrackKind::Video) {
        for (int i = tracks.size() - 1; i >= 0; --i) {
            if (usable(tracks.at(i))) {
                return &tracks.at(i);
            }
        }
    } else {
        for (int i = 0; i < tracks.size(); ++i) {
            if (usable(tracks.at(i))) {
                return &tracks.at(i);
            }
        }
    }
    return nullptr;
}

} // namespace

ApplicationController::ApplicationController(SettingsService *settings, ProjectService *projects,
                                             MediaProbeService *probes,
                                             RecentProjectsModel *recentProjects,
                                             MediaCacheService *cache, PlaybackEngine *playback,
                                             QObject *parent)
    : QObject(parent)
    , settings_(settings)
    , projects_(projects)
    , probes_(probes)
    , recentProjects_(recentProjects)
    , mediaFilter_(new MediaFilterModel(this))
    , cache_(cache)
    , playback_(playback)
{
    Q_ASSERT(settings_);
    Q_ASSERT(projects_);
    Q_ASSERT(probes_);
    Q_ASSERT(recentProjects_);

    connect(projects_, &ProjectService::projectChanged, this,
            [this] { attachProject(projects_->project()); });
    connect(projects_, &ProjectService::filePathChanged, this,
            &ApplicationController::filePathChanged);
    connect(probes_, &MediaProbeService::finished, this,
            &ApplicationController::handleProbeFinished);
    connect(probes_, &MediaProbeService::activeProbesChanged, this,
            &ApplicationController::activeProbesChanged);
    connect(mediaFilter_, &MediaFilterModel::countChanged, this,
            &ApplicationController::filteredMediaCountChanged);
    connect(mediaFilter_, &MediaFilterModel::filterTextChanged, this,
            &ApplicationController::mediaFilterChanged);
    connect(mediaFilter_, &MediaFilterModel::mediaTypeChanged, this,
            &ApplicationController::mediaTypeFilterChanged);

    if (cache_) {
        connect(cache_, &MediaCacheService::thumbnailReady, this,
                [this](const QString &, const QString &) {
                    ++mediaCacheRevision_;
                    emit mediaCacheRevisionChanged();
                });
        connect(cache_, &MediaCacheService::waveformReady, this,
                [this](const QString &, const QString &) {
                    ++mediaCacheRevision_;
                    emit mediaCacheRevisionChanged();
                });
        connect(cache_, &MediaCacheService::activeJobsChanged, this,
                &ApplicationController::mediaCacheRevisionChanged);
    }
    connectPlayback();

    exportService_ = new ExportService(this);
    connect(exportService_, &ExportService::finished, this,
            [this](bool ok, const QString &error, const QString &path) {
                if (ok) {
                    announce(QStringLiteral("Export finished: %1").arg(QFileInfo(path).fileName()),
                             QStringLiteral("success"));
                } else if (!error.isEmpty()) {
                    announce(error, QStringLiteral("error"));
                }
            });

    captionService_ = new CaptionService(this);
    connect(captionService_, &CaptionService::progress, this,
            &ApplicationController::captionsProgress);
    connect(captionService_, &CaptionService::finished, this,
            [this](bool ok, const QString &error, const QVariantList &cues) {
                const QString clipId = pendingCaptionClipId_;
                pendingCaptionClipId_.clear();
                if (!ok || clipId.isEmpty()) {
                    emit captionsFinished(false, error, clipId);
                    return;
                }
                QVector<CaptionCue> parsed;
                for (const QVariant &value : cues) {
                    const QVariantMap map = value.toMap();
                    CaptionCue cue;
                    cue.startFrame = map.value(QStringLiteral("startFrame")).toLongLong();
                    cue.endFrame = map.value(QStringLiteral("endFrame")).toLongLong();
                    cue.text = map.value(QStringLiteral("text")).toString();
                    if (cue.endFrame > cue.startFrame && !cue.text.isEmpty()) {
                        parsed.append(cue);
                    }
                }
                if (parsed.isEmpty()) {
                    emit captionsFinished(false,
                                          QStringLiteral("No speech was detected in the clip."),
                                          clipId);
                    return;
                }
                const QVariantMap result = mutateCreative(
                    clipId, QStringLiteral("Add captions"), [parsed](CreativeClip &creative) {
                        creative.captions = parsed;
                        creative.captionStyle.enabled = true;
                    });
                if (!result.value(QStringLiteral("ok")).toBool()) {
                    emit captionsFinished(false,
                                          result.value(QStringLiteral("error")).toString(),
                                          clipId);
                    return;
                }
                announce(QStringLiteral("Added %1 caption cue(s)").arg(parsed.size()),
                         QStringLiteral("success"));
                emit captionsFinished(true, QString(), clipId);
            });

    attachProject(projects_->project());
}

Project *ApplicationController::project() const
{
    return project_;
}

QAbstractItemModel *ApplicationController::mediaModel() const
{
    return mediaFilter_;
}

int ApplicationController::mediaCount() const
{
    return project_ ? project_->mediaCount() : 0;
}

int ApplicationController::filteredMediaCount() const
{
    return mediaFilter_->count();
}

QString ApplicationController::mediaFilter() const
{
    return mediaFilter_->filterText();
}

QString ApplicationController::mediaTypeFilter() const
{
    return mediaFilter_->mediaType();
}

int ApplicationController::mediaRevision() const
{
    return project_ ? project_->mediaRevision() : 0;
}

bool ApplicationController::dirty() const
{
    return project_ && project_->dirty();
}

QString ApplicationController::filePath() const
{
    return projects_->filePath();
}

QString ApplicationController::windowTitle() const
{
    if (!project_) {
        return QStringLiteral("Veyra Studio");
    }
    return QStringLiteral("%1%2 — Veyra Studio")
        .arg(project_->name(), project_->dirty() ? QStringLiteral(" •") : QString());
}

int ApplicationController::activeProbes() const
{
    return probes_->activeProbes();
}

QString ApplicationController::appVersion() const
{
    return applicationVersion();
}

QString ApplicationController::qtVersion() const
{
    return QString::fromLatin1(qVersion());
}

QString ApplicationController::ffmpegVersion() const
{
    return FFmpegProbe::ffmpegVersion();
}

int ApplicationController::projectFormatVersion() const
{
    return kProjectFormatVersion;
}

int ApplicationController::activeCacheJobs() const
{
    return cache_ ? cache_->activeJobs() : 0;
}

QString ApplicationController::previewSource() const
{
    if (!playback_ || !project_) {
        return {};
    }
    return QStringLiteral("image://preview/frame?rev=%1").arg(previewRevision_);
}

void ApplicationController::connectPlayback()
{
    if (!playback_) {
        return;
    }
    connect(playback_, &PlaybackEngine::positionFrameChanged, this, [this] {
        if (!project_ || syncingPlayhead_) {
            return;
        }
        syncingPlayhead_ = true;
        project_->timelineModel()->setPlayheadFrame(playback_->positionFrame());
        syncingPlayhead_ = false;
    });
}

void ApplicationController::notifyPreviewFrame()
{
    ++previewRevision_;
    emit previewRevisionChanged();
}

void ApplicationController::syncPlaybackCanvas()
{
    if (!playback_ || !project_) {
        return;
    }
    playback_->setTimeline(project_->timelineModel(), project_->mediaBin(),
                           project_->settings()->width(), project_->settings()->height());
}

void ApplicationController::attachProject(Project *project)
{
    if (exportService_ && exportService_->exporting()) {
        exportService_->cancel();
    }
    if (project_) {
        disconnect(project_, nullptr, this, nullptr);
    }
    project_ = project;

    if (timeline_) {
        disconnect(timelineChangedConnection_);
        disconnect(timelinePlayheadConnection_);
        disconnect(timelineClipsConnection_);
        disconnect(settingsPlaybackConnection_);
        timeline_ = nullptr;
    }

    if (project_) {
        connect(project_, &Project::dirtyChanged, this, &ApplicationController::dirtyChanged);
        connect(project_, &Project::dirtyChanged, this,
                &ApplicationController::windowTitleChanged);
        connect(project_, &Project::nameChanged, this,
                &ApplicationController::windowTitleChanged);
        connect(project_, &Project::metadataChanged, this,
                &ApplicationController::windowTitleChanged);
        connect(project_, &Project::mediaCountChanged, this,
                &ApplicationController::mediaCountChanged);
        connect(project_, &Project::mediaRevisionChanged, this,
                &ApplicationController::mediaRevisionChanged);
        mediaFilter_->setSourceModel(project_->mediaBin());
        mediaFilter_->setFilterText(QString());
        mediaFilter_->setMediaType(QString());

        timeline_ = project_->timelineModel();
        if (timeline_) {
            timelineChangedConnection_ =
                connect(timeline_, &Timeline::changed, this, [this] {
                    refreshBeatSnapFrames();
                    if (playback_) {
                        playback_->refresh();
                    }
                });
            timelinePlayheadConnection_ =
                connect(timeline_, &Timeline::playheadFrameChanged, this, [this] {
                    if (!playback_ || !timeline_ || syncingPlayhead_) {
                        return;
                    }
                    playback_->seek(timeline_->playheadFrame());
                });
            timelineClipsConnection_ =
                connect(timeline_, &Timeline::clipsChanged, this,
                        &ApplicationController::mediaCacheRevisionChanged);
        }
        settingsPlaybackConnection_ =
            connect(project_->settings(), &ProjectSettings::changed, this, [this] {
                syncPlaybackCanvas();
            });
        syncPlaybackCanvas();
        if (exportService_) {
            exportService_->setSource(timeline_, project_->mediaBin());
        }
        refreshBeatSnapFrames();
        for (const MediaAsset &asset : project_->mediaBin()->assets()) {
            requestAssetCaches(asset);
        }
    } else {
        mediaFilter_->setSourceModel(nullptr);
        mediaFilter_->setFilterText(QString());
        mediaFilter_->setMediaType(QString());
        // The old document is about to be destroyed. Drop every pointer to it
        // so a running playback timer or a later export cannot touch freed
        // memory.
        if (playback_) {
            playback_->setTimeline(nullptr, nullptr, 1080, 1920);
        }
        if (exportService_) {
            exportService_->setSource(nullptr, nullptr);
        }
    }

    emit projectChanged();
    emit timelineModelChanged();
    emit previewRevisionChanged();
    emit mediaCacheRevisionChanged();
    emit mediaModelChanged();
    emit mediaCountChanged();
    emit mediaRevisionChanged();
    emit filteredMediaCountChanged();
    emit dirtyChanged();
    emit windowTitleChanged();
}

void ApplicationController::refreshBeatSnapFrames()
{
    if (!timeline_ || !project_) {
        return;
    }
    QVector<qint64> frames;
    for (const TimelineTrack &track : timeline_->tracks()) {
        if (!track.clips) {
            continue;
        }
        for (const TimelineClip &clip : track.clips->clips()) {
            const auto analysis = project_->beats().constFind(clip.assetId);
            if (analysis == project_->beats().constEnd()) {
                continue;
            }
            const qint64 duration = timeline_->clipDurationFrames(clip);
            const qint64 sourceSpan = std::max<qint64>(1, clip.sourceOutUs - clip.sourceInUs);
            for (const BeatMarker &marker : analysis.value().markers) {
                const double sourceFraction =
                    std::clamp(static_cast<double>(marker.timeUs - clip.sourceInUs) / sourceSpan,
                               0.0, 1.0);
                const double outputFraction =
                    clip.creative.speed.enabled
                        ? clip.creative.speed.outputFractionForSourceFraction(sourceFraction)
                        : sourceFraction;
                frames.append(clip.startFrame
                              + static_cast<qint64>(
                                  std::llround(outputFraction * duration)));
            }
        }
    }
    timeline_->setBeatSnapFrames(frames);
}

void ApplicationController::setStatus(const QString &message, const QString &kind)
{
    if (statusMessage_ == message && statusKind_ == kind) {
        return;
    }
    statusMessage_ = message;
    statusKind_ = kind;
    emit statusMessageChanged();
}

void ApplicationController::announce(const QString &message, const QString &kind)
{
    setStatus(message, kind);
    emit toastRequested(message, kind);
}

void ApplicationController::registerRecentProject()
{
    if (!project_ || !projects_->hasFilePath()) {
        return;
    }
    recentProjects_->addProject(projects_->filePath(), project_->name());
    settings_->setLastProjectPath(projects_->filePath());
}

QVariantMap ApplicationController::restoreLastSessionIfRequested()
{
    QVariantMap result;
    result.insert(QStringLiteral("attempted"), false);

    if (!settings_->reopenLastProject()) {
        return result;
    }
    const QString path = settings_->lastProjectPath();
    if (path.isEmpty()) {
        return result;
    }

    result.insert(QStringLiteral("attempted"), true);
    if (!QFileInfo::exists(path)) {
        setStatus(QStringLiteral("Last project could not be found"), QStringLiteral("warning"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      QStringLiteral("The last project “%1” could not be found. It may have been "
                                     "moved or deleted.")
                          .arg(path));
        return result;
    }

    if (!projects_->openProject(path)) {
        setStatus(QStringLiteral("Could not reopen last project"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), projects_->lastError());
        return result;
    }

    registerRecentProject();
    setMediaFilter(QString());
    setStatus(QStringLiteral("Project opened"), QStringLiteral("success"));
    probeMissingAssets();
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("filePath"), projects_->filePath());
    return result;
}

QVariantMap ApplicationController::createProject(const QString &name, const QString &directory,
                                                 int width, int height, double frameRate,
                                                 int audioSampleRate)
{
    QVariantMap result;
    const QString targetDirectory =
        directory.trimmed().isEmpty() ? settings_->defaultProjectDirectory() : directory.trimmed();
    const QString targetPath = ProjectService::suggestFilePath(name, targetDirectory);

    if (!projects_->createNewProject(name, targetPath, width, height, frameRate,
                                     audioSampleRate)) {
        setStatus(QStringLiteral("Could not create project"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), projects_->lastError());
        return result;
    }

    registerRecentProject();
    setMediaFilter(QString());
    announce(QStringLiteral("Project “%1” created").arg(project_->name()),
             QStringLiteral("success"));
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("filePath"), projects_->filePath());
    return result;
}

QVariantMap ApplicationController::openProject(const QUrl &url)
{
    if (!url.isLocalFile()) {
        setStatus(QStringLiteral("Could not open project"), QStringLiteral("error"));
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      QStringLiteral("Veyra Studio only opens local project files."));
        return result;
    }
    return openProjectPath(url.toLocalFile());
}

QVariantMap ApplicationController::openProjectPath(const QString &path)
{
    QVariantMap result;
    if (!projects_->openProject(path)) {
        setStatus(QStringLiteral("Could not open project"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), projects_->lastError());
        return result;
    }

    registerRecentProject();
    setMediaFilter(QString());
    announce(QStringLiteral("Project opened"), QStringLiteral("success"));
    probeMissingAssets();
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("filePath"), projects_->filePath());
    return result;
}

QVariantMap ApplicationController::saveProject()
{
    QVariantMap result;
    if (!projects_->hasFilePath()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("needsPath"), true);
        return result;
    }
    if (!projects_->saveProject()) {
        setStatus(QStringLiteral("Could not save project"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), projects_->lastError());
        return result;
    }

    registerRecentProject();
    announce(QStringLiteral("Project saved"), QStringLiteral("success"));
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("filePath"), projects_->filePath());
    return result;
}

QVariantMap ApplicationController::saveProjectAs(const QUrl &url)
{
    QVariantMap result;
    if (!url.isLocalFile()) {
        setStatus(QStringLiteral("Could not save project"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      QStringLiteral("Veyra Studio only saves projects to local folders."));
        return result;
    }

    if (!projects_->saveProjectAs(url.toLocalFile())) {
        setStatus(QStringLiteral("Could not save project"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), projects_->lastError());
        return result;
    }

    registerRecentProject();
    announce(QStringLiteral("Project saved"), QStringLiteral("success"));
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("filePath"), projects_->filePath());
    return result;
}

QVariantMap ApplicationController::importMedia(const QVariantList &urls)
{
    QVariantMap result;
    int added = 0;
    int skipped = 0;
    int failed = 0;
    QStringList errors;

    for (const QVariant &value : urls) {
        QString path;
        if (value.userType() == QMetaType::QUrl) {
            const QUrl url = value.toUrl();
            path = url.isLocalFile() ? url.toLocalFile() : QString();
        } else {
            path = value.toString();
            if (path.startsWith(QLatin1String("file://"))) {
                path = QUrl(path).toLocalFile();
            }
        }

        if (path.isEmpty()) {
            ++failed;
            errors.append(QStringLiteral("A selected item is not a local file."));
            continue;
        }

        const QFileInfo info(path);
        if (!info.exists() || !info.isFile() || !info.isReadable()) {
            ++failed;
            errors.append(QStringLiteral("“%1” could not be read.").arg(info.fileName()));
            continue;
        }
        if (!isSupportedMediaExtension(info.suffix())) {
            ++failed;
            errors.append(QStringLiteral("“%1” has an unsupported media type.")
                              .arg(info.fileName()));
            continue;
        }
        if (project_->mediaBin()->indexOfPath(info.absoluteFilePath()) >= 0) {
            ++skipped;
            continue;
        }

        MediaAsset asset;
        asset.id = MediaAsset::makeId();
        asset.name = info.fileName();
        asset.filePath = info.absoluteFilePath();
        asset.type = mediaTypeFromExtension(info.suffix());
        asset.fileSize = info.size();
        asset.addedAt = QDateTime::currentDateTimeUtc();
        asset.metadataReady = false;
        if (!settings_->probeMediaMetadata()) {
            asset.probeError = QStringLiteral("Metadata probing is disabled in Preferences.");
        }

        QString addError;
        if (!project_->mediaBin()->addAsset(asset, &addError)) {
            ++failed;
            errors.append(addError);
            continue;
        }

        ++added;
        requestAssetCaches(asset);
        if (settings_->probeMediaMetadata()) {
            probes_->probe(asset.id, asset.filePath);
        }
    }

    if (added > 0) {
        setMediaFilter(QString());
    }

    if (failed > 0) {
        setStatus(QStringLiteral("Imported %1 · %2 could not be added").arg(added).arg(failed),
                  QStringLiteral("warning"));
        emit toastRequested(QStringLiteral("Imported %1 file(s); %2 failed").arg(added).arg(failed),
                            QStringLiteral("warning"));
    } else if (added > 0) {
        announce(QStringLiteral("Imported %1 file(s)").arg(added), QStringLiteral("success"));
    } else if (skipped > 0) {
        announce(QStringLiteral("Those files are already in the media bin"),
                 QStringLiteral("info"));
    }

    result.insert(QStringLiteral("ok"), failed == 0);
    result.insert(QStringLiteral("added"), added);
    result.insert(QStringLiteral("skipped"), skipped);
    result.insert(QStringLiteral("failed"), failed);
    result.insert(QStringLiteral("errors"), errors);
    return result;
}

bool ApplicationController::removeMedia(const QString &assetId)
{
    if (!project_) {
        return false;
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value()) {
        return false;
    }
    if (timeline_) {
        const QStringList clipIds = timeline_->clipIdsForAsset(assetId);
        if (!clipIds.isEmpty()) {
            announce(QStringLiteral("“%1” is used by %2 clip%3. Remove or relink those "
                                    "clips before removing the media item.")
                         .arg(asset->name)
                         .arg(clipIds.size())
                         .arg(clipIds.size() == 1 ? QString() : QStringLiteral("s")),
                     QStringLiteral("warning"));
            return false;
        }
    }
    if (!project_->mediaBin()->removeById(assetId)) {
        return false;
    }
    announce(QStringLiteral("Removed “%1” from the project").arg(asset->name),
             QStringLiteral("info"));
    return true;
}

QVariantMap ApplicationController::updateProjectSettings(const QString &name, int width, int height,
                                                         double frameRate, int audioSampleRate)
{
    QVariantMap result;
    QString error;
    if (!Project::validateName(name, &error)) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), error);
        return result;
    }
    if (!ProjectSettings::validateValues(width, height, frameRate, audioSampleRate, &error)) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), error);
        return result;
    }

    if (!project_->setName(name, &error)) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), error);
        return result;
    }
    if (!project_->setSettings(width, height, frameRate, audioSampleRate, &error)) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), error);
        return result;
    }

    announce(QStringLiteral("Project settings updated"), QStringLiteral("success"));
    result.insert(QStringLiteral("ok"), true);
    return result;
}

void ApplicationController::setMediaFilter(const QString &text)
{
    mediaFilter_->setFilterText(text);
}

void ApplicationController::setMediaTypeFilter(const QString &mediaType)
{
    mediaFilter_->setMediaType(mediaType);
}

QVariantMap ApplicationController::mediaDetails(const QString &assetId) const
{
    QVariantMap details;
    if (!project_) {
        return details;
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value()) {
        return details;
    }

    details.insert(QStringLiteral("id"), asset->id);
    details.insert(QStringLiteral("name"), asset->name);
    details.insert(QStringLiteral("filePath"), asset->filePath);
    details.insert(QStringLiteral("typeKey"), asset->typeKey());
    details.insert(QStringLiteral("typeLabel"), asset->typeLabel());
    details.insert(QStringLiteral("durationMs"), asset->durationMs);
    details.insert(QStringLiteral("durationLabel"), asset->durationLabel());
    details.insert(QStringLiteral("width"), asset->width);
    details.insert(QStringLiteral("height"), asset->height);
    details.insert(QStringLiteral("resolutionLabel"), asset->resolutionLabel());
    details.insert(QStringLiteral("frameRate"), asset->frameRate);
    details.insert(QStringLiteral("frameRateLabel"), asset->frameRateLabel());
    details.insert(QStringLiteral("hasAudio"), asset->hasAudio);
    details.insert(QStringLiteral("audioLabel"), asset->audioLabel());
    details.insert(QStringLiteral("fileSize"), asset->fileSize);
    details.insert(QStringLiteral("fileSizeLabel"), asset->fileSizeLabel());
    details.insert(QStringLiteral("videoCodec"), asset->videoCodec);
    details.insert(QStringLiteral("audioCodec"), asset->audioCodec);
    details.insert(QStringLiteral("audioSampleRate"), asset->audioSampleRate);
    details.insert(QStringLiteral("audioChannels"), asset->audioChannels);
    details.insert(QStringLiteral("metadataReady"), asset->metadataReady);
    details.insert(QStringLiteral("probeError"), asset->probeError);
    details.insert(QStringLiteral("fileExists"), asset->fileExists);
    details.insert(QStringLiteral("folderPath"), QFileInfo(asset->filePath).absolutePath());
    details.insert(QStringLiteral("addedAt"),
                   asset->addedAt.isValid()
                       ? QLocale::system().toString(asset->addedAt.toLocalTime(),
                                                    QLocale::ShortFormat)
                       : QString());
    return details;
}

QString ApplicationController::thumbnailUrl(const QString &assetId) const
{
    if (!cache_ || !project_) {
        return {};
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value() || !asset->fileExists) {
        return {};
    }
    const QString path = cache_->thumbnailPath(assetId, asset->filePath);
    return QFileInfo::exists(path) ? QUrl::fromLocalFile(path).toString() : QString();
}

QVariantList ApplicationController::waveformPeaks(const QString &assetId) const
{
    if (!cache_ || !project_) {
        return {};
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value() || !asset->fileExists) {
        return {};
    }
    return cache_->loadWaveform(cache_->waveformPath(assetId, asset->filePath));
}

void ApplicationController::requestAssetCaches(const MediaAsset &asset)
{
    if (!cache_ || asset.filePath.isEmpty() || !QFileInfo::exists(asset.filePath)) {
        return;
    }
    const bool wantsThumbnail =
        asset.type == MediaType::Video || asset.type == MediaType::Image;
    if (wantsThumbnail) {
        cache_->requestThumbnail(asset.id, asset.filePath, asset.type);
    }
    if (asset.type == MediaType::Audio
        || (asset.type == MediaType::Video && asset.hasAudio)) {
        cache_->requestWaveform(asset.id, asset.filePath);
    }
}

void ApplicationController::requestMediaCaches(const QString &assetId)
{
    if (!project_) {
        return;
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (asset.has_value()) {
        requestAssetCaches(*asset);
    }
}

QVariantMap ApplicationController::addClipAt(const QString &assetId, const QString &trackId,
                                             qint64 startFrame)
{
    QVariantMap result;
    if (!project_ || !timeline_) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("No project is open."));
        return result;
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("That media item is not in the project."));
        return result;
    }
    const auto track = timeline_->trackById(trackId);
    if (!track.has_value()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("The target track no longer exists."));
        return result;
    }
    if (track->locked) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("The target track is locked."));
        return result;
    }
    if ((track->kind == TrackKind::Audio) != (asset->type == MediaType::Audio)) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      track->kind == TrackKind::Audio
                          ? QStringLiteral("Only audio files can be placed on audio tracks.")
                          : QStringLiteral("Only video and image files can be placed on video "
                                           "tracks. Video audio is mixed automatically."));
        return result;
    }
    const QString clipId = timeline_->addClip(assetId, trackId, std::max<qint64>(0, startFrame));
    if (clipId.isEmpty()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      QStringLiteral("The clip could not be created. Check the source media and "
                                     "track state."));
        return result;
    }
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("clipId"), clipId);
    return result;
}

QVariantMap ApplicationController::insertClipAtPlayhead(const QString &assetId,
                                                        const QString &trackId)
{
    if (!timeline_) {
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("No project is open."));
        return result;
    }
    return addClipAt(assetId, trackId, timeline_->playheadFrame());
}

QVariantMap ApplicationController::appendClipToTrack(const QString &assetId,
                                                     const QString &trackId)
{
    if (!timeline_) {
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("No project is open."));
        return result;
    }
    qint64 end = 0;
    if (auto *clips = timeline_->clipsForTrack(trackId)) {
        for (const TimelineClip &clip : clips->clips()) {
            end = std::max(end, timeline_->clipEndFrame(clip));
        }
    }
    return addClipAt(assetId, trackId, end);
}

QVariantMap ApplicationController::insertMediaAtPlayhead(const QString &assetId)
{
    if (!project_ || !timeline_) {
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("No project is open."));
        return result;
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value()) {
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("That media item is not in the project."));
        return result;
    }
    const TrackKind wanted = asset->type == MediaType::Audio ? TrackKind::Audio : TrackKind::Video;
    if (const TimelineTrack *track = preferredTrackFor(timeline_, wanted)) {
        return addClipAt(assetId, track->id, timeline_->playheadFrame());
    }
    QVariantMap result;
    result.insert(QStringLiteral("ok"), false);
    result.insert(QStringLiteral("error"), QStringLiteral("There is no unlocked track for this media."));
    return result;
}

QVariantMap ApplicationController::appendMediaToTimeline(const QString &assetId)
{
    if (!project_ || !timeline_) {
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("No project is open."));
        return result;
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value()) {
        QVariantMap result;
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("That media item is not in the project."));
        return result;
    }
    const TrackKind wanted = asset->type == MediaType::Audio ? TrackKind::Audio : TrackKind::Video;
    if (const TimelineTrack *track = preferredTrackFor(timeline_, wanted)) {
        return appendClipToTrack(assetId, track->id);
    }
    QVariantMap result;
    result.insert(QStringLiteral("ok"), false);
    result.insert(QStringLiteral("error"), QStringLiteral("There is no unlocked track for this media."));
    return result;
}

QVariantList ApplicationController::musicLibrary() const
{
    QVariantList tracks;
    QStringList roots;
    const QString configured = settings_ ? settings_->musicDirectory() : QString();
    if (!configured.isEmpty()) {
        roots.append(configured);
    }
    const QStringList standard =
        QStandardPaths::standardLocations(QStandardPaths::MusicLocation);
    for (const QString &location : standard) {
        if (!roots.contains(location)) {
            roots.append(location);
        }
    }

    const QStringList filters = {QStringLiteral("*.mp3"),  QStringLiteral("*.wav"),
                                 QStringLiteral("*.flac"), QStringLiteral("*.m4a"),
                                 QStringLiteral("*.aac"),  QStringLiteral("*.ogg"),
                                 QStringLiteral("*.opus"), QStringLiteral("*.wma"),
                                 QStringLiteral("*.aiff"), QStringLiteral("*.aif")};
    QSet<QString> seen;
    for (const QString &root : roots) {
        if (tracks.size() >= 600) {
            break;
        }
        QDir directory(root);
        if (!directory.exists()) {
            continue;
        }
        QDirIterator it(root, filters, QDir::Files | QDir::Readable,
                        QDirIterator::Subdirectories);
        while (it.hasNext() && tracks.size() < 600) {
            it.next();
            const QString path = it.filePath();
            if (seen.contains(path)) {
                continue;
            }
            seen.insert(path);
            const QFileInfo info(path);
            QVariantMap entry;
            entry.insert(QStringLiteral("name"), info.completeBaseName());
            entry.insert(QStringLiteral("fileName"), info.fileName());
            entry.insert(QStringLiteral("path"), info.absoluteFilePath());
            entry.insert(QStringLiteral("folder"),
                         QDir(info.absolutePath()).dirName());
            entry.insert(QStringLiteral("size"), info.size());
            entry.insert(QStringLiteral("modified"), info.lastModified());
            tracks.append(entry);
        }
    }

    std::sort(tracks.begin(), tracks.end(), [](const QVariant &left, const QVariant &right) {
        const QVariantMap a = left.toMap();
        const QVariantMap b = right.toMap();
        const int byName = a.value(QStringLiteral("name")).toString().localeAwareCompare(
            b.value(QStringLiteral("name")).toString());
        if (byName != 0) {
            return byName < 0;
        }
        return a.value(QStringLiteral("path")).toString()
               < b.value(QStringLiteral("path")).toString();
    });
    return tracks;
}

QVariantMap ApplicationController::addMusicToTimeline(const QString &path)
{
    QVariantMap result;
    auto fail = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), message}};
    };
    if (!project_ || !timeline_) {
        return fail(QStringLiteral("No project is open."));
    }
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || !info.isReadable()) {
        return fail(QStringLiteral("“%1” could not be read.").arg(info.fileName()));
    }
    if (mediaTypeFromExtension(info.suffix()) != MediaType::Audio) {
        return fail(QStringLiteral("“%1” is not an audio file.").arg(info.fileName()));
    }

    if (project_->mediaBin()->indexOfPath(info.absoluteFilePath()) < 0) {
        const QVariantMap imported = importMedia({info.absoluteFilePath()});
        if (!imported.value(QStringLiteral("ok")).toBool()) {
            const QStringList errors = imported.value(QStringLiteral("errors")).toStringList();
            return fail(errors.isEmpty() ? QStringLiteral("The track could not be imported.")
                                         : errors.first());
        }
    }
    const int index = project_->mediaBin()->indexOfPath(info.absoluteFilePath());
    if (index < 0) {
        return fail(QStringLiteral("The track could not be added to the project."));
    }
    MediaAsset asset = project_->mediaBin()->assets().at(index);
    // The asynchronous probe that runs after import may not have completed
    // yet, and a clip cannot be created without a duration. Probe the header
    // synchronously here so adding a library track always lands on the
    // timeline in the same action.
    if (asset.durationMs <= 0 && settings_ && settings_->probeMediaMetadata()) {
        const ProbeResult probe = FFmpegProbe::probe(asset.filePath);
        if (probe.ok && probe.durationMs > 0) {
            if (probe.type != MediaType::Unknown) {
                asset.type = probe.type;
            }
            asset.durationMs = probe.durationMs;
            asset.width = probe.width;
            asset.height = probe.height;
            asset.frameRate = probe.frameRate;
            asset.hasAudio = probe.hasAudio;
            asset.videoCodec = probe.videoCodec;
            asset.audioCodec = probe.audioCodec;
            asset.audioSampleRate = probe.audioSampleRate;
            asset.audioChannels = probe.audioChannels;
            if (probe.fileSize >= 0) {
                asset.fileSize = probe.fileSize;
            }
            asset.metadataReady = true;
            asset.probeError.clear();
            project_->mediaBin()->updateAsset(asset);
        }
    }
    // Music should never silently hide an existing clip. When the playhead is
    // inside a clip on the audio track, append after the track's last clip;
    // otherwise insert exactly at the playhead.
    QVariantMap added;
    const TimelineTrack *audioTrack = preferredTrackFor(timeline_, TrackKind::Audio);
    bool occupied = false;
    if (audioTrack) {
        if (const TimelineClipModel *clips = timeline_->clipsForTrack(audioTrack->id)) {
            const qint64 playhead = timeline_->playheadFrame();
            for (const TimelineClip &clip : clips->clips()) {
                if (playhead >= clip.startFrame && playhead < timeline_->clipEndFrame(clip)) {
                    occupied = true;
                    break;
                }
            }
        }
    }
    added = occupied ? appendClipToTrack(asset.id, audioTrack->id)
                     : insertMediaAtPlayhead(asset.id);
    added.insert(QStringLiteral("assetId"), asset.id);
    if (added.value(QStringLiteral("ok")).toBool()) {
        announce(QStringLiteral("Added “%1” to the timeline").arg(asset.name),
                 QStringLiteral("success"));
    }
    return added;
}

QVariantMap ApplicationController::captionEngineInfo() const
{
    return CaptionService::engineInfo();
}

QVariantMap ApplicationController::startCaptions(const QString &clipId, const QString &language)
{
    QVariantMap result;
    auto fail = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), message}};
    };
    if (!timeline_ || !project_) {
        return fail(QStringLiteral("No project is open."));
    }
    if (captionService_ && captionService_->running()) {
        return fail(QStringLiteral("A transcription is already running."));
    }
    const auto clip = timeline_->clipById(clipId);
    if (!clip.has_value()) {
        return fail(QStringLiteral("The clip no longer exists."));
    }
    const auto asset = project_->mediaBin()->assetById(clip->assetId);
    if (!asset.has_value() || !(asset->hasAudio || asset->type == MediaType::Audio)) {
        return fail(QStringLiteral("This clip has no audio to transcribe."));
    }
    const QVariantMap engine = CaptionService::engineInfo();
    if (!engine.value(QStringLiteral("available")).toBool()) {
        return fail(engine.value(QStringLiteral("message")).toString());
    }

    CaptionService::Request request;
    request.source.clipId = clip->id;
    request.source.path = asset->filePath;
    request.source.startFrame = 0;
    request.source.endFrame = timeline_->clipDurationFrames(*clip);
    request.source.sourceInUs = clip->sourceInUs;
    request.source.sourceOutUs = clip->sourceOutUs;
    request.source.speed = timeline_->effectiveClipSpeed(*clip);
    request.source.volume = 1.0;
    request.fps = timeline_->fps();
    request.sampleRate = timeline_->audioSampleRate();
    request.language = language;
    pendingCaptionClipId_ = clipId;
    captionService_->start(request);
    announce(QStringLiteral("Transcribing the clip audio…"), QStringLiteral("info"));
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("started"), true}};
}

void ApplicationController::cancelCaptions()
{
    if (captionService_) {
        captionService_->cancel();
    }
    pendingCaptionClipId_.clear();
}

QVariantMap ApplicationController::importCaptions(const QString &clipId, const QUrl &url)
{
    auto fail = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), message}};
    };
    if (!timeline_) {
        return fail(QStringLiteral("No project is open."));
    }
    if (!url.isLocalFile()) {
        return fail(QStringLiteral("Choose a local .srt file."));
    }
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("The subtitle file could not be read."));
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    QVector<CaptionCue> cues;
    QString error;
    if (!CaptionService::parseSrt(text, timeline_->fps(), &cues, &error)) {
        return fail(error);
    }
    const QVariantMap result = mutateCreative(
        clipId, QStringLiteral("Import captions"), [cues](CreativeClip &creative) {
            creative.captions = cues;
            creative.captionStyle.enabled = true;
        });
    if (!result.value(QStringLiteral("ok")).toBool()) {
        return result;
    }
    announce(QStringLiteral("Imported %1 caption cue(s)").arg(cues.size()),
             QStringLiteral("success"));
    return QVariantMap{{QStringLiteral("ok"), true},
                       {QStringLiteral("count"), cues.size()}};
}

QVariantMap ApplicationController::setCaptionsEnabled(const QString &clipId, bool enabled)
{
    return mutateCreative(clipId, enabled ? QStringLiteral("Show captions")
                                          : QStringLiteral("Hide captions"),
                          [enabled](CreativeClip &creative) {
                              creative.captionStyle.enabled = enabled;
                          });
}

QVariantMap ApplicationController::updateCaptionCue(const QString &clipId, int index,
                                                    const QString &text)
{
    return mutateCreative(clipId, QStringLiteral("Edit caption"),
                          [index, text](CreativeClip &creative) {
                              if (index >= 0 && index < creative.captions.size()) {
                                  creative.captions[index].text = text;
                              }
                          });
}

QVariantMap ApplicationController::removeCaptionCue(const QString &clipId, int index)
{
    return mutateCreative(clipId, QStringLiteral("Remove caption"),
                          [index](CreativeClip &creative) {
                              if (index >= 0 && index < creative.captions.size()) {
                                  creative.captions.removeAt(index);
                              }
                          });
}

QVariantMap ApplicationController::setCaptionStyle(const QString &clipId,
                                                   const QVariantMap &style)
{
    const TextLayer layer = TextLayer::fromJson(QJsonObject::fromVariantMap(style));
    return mutateCreative(clipId, QStringLiteral("Change caption style"),
                          [layer](CreativeClip &creative) {
                              const bool enabled = creative.captionStyle.enabled;
                              creative.captionStyle = layer;
                              creative.captionStyle.enabled = enabled;
                          });
}

QVariantMap ApplicationController::clearCaptions(const QString &clipId)
{
    return mutateCreative(clipId, QStringLiteral("Remove captions"), [](CreativeClip &creative) {
        creative.captions.clear();
        creative.captionStyle.enabled = false;
    });
}

QVariantMap ApplicationController::exportCaptions(const QString &clipId, const QUrl &url)
{
    auto fail = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), message}};
    };
    if (!timeline_) {
        return fail(QStringLiteral("No project is open."));
    }
    if (!url.isLocalFile()) {
        return fail(QStringLiteral("Choose a local .srt file."));
    }
    const auto clip = timeline_->clipById(clipId);
    if (!clip.has_value() || clip->creative.captions.isEmpty()) {
        return fail(QStringLiteral("This clip has no captions to export."));
    }
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return fail(QStringLiteral("The subtitle file could not be written."));
    }
    const QString srt = CaptionService::toSrt(clip->creative.captions, timeline_->fps());
    file.write(srt.toUtf8());
    file.close();
    return QVariantMap{{QStringLiteral("ok"), true},
                       {QStringLiteral("path"), url.toLocalFile()}};
}

void ApplicationController::showToast(const QString &message, const QString &kind)
{
    announce(message, kind);
}QVariantMap ApplicationController::relinkMedia(const QString &assetId, const QUrl &url)
{
    QVariantMap result;
    if (!project_) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("No project is open."));
        return result;
    }
    if (!url.isLocalFile()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("Choose a local file to relink."));
        return result;
    }
    const auto existing = project_->mediaBin()->assetById(assetId);
    if (!existing.has_value()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("That media item no longer exists."));
        return result;
    }
    const QFileInfo info(url.toLocalFile());
    if (!info.exists() || !info.isFile() || !info.isReadable()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("The selected file cannot be read."));
        return result;
    }
    if (!isSupportedMediaExtension(info.suffix())) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("That file type is not supported."));
        return result;
    }
    const int other = project_->mediaBin()->indexOfPath(info.absoluteFilePath());
    if (other >= 0 && project_->mediaBin()->assets().at(other).id != assetId) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      QStringLiteral("Another media item already uses that file."));
        return result;
    }

    const MediaType replacementType = mediaTypeFromExtension(info.suffix());
    if (replacementType != MediaType::Unknown && existing->type != MediaType::Unknown
        && replacementType != existing->type) {
        result.insert(
            QStringLiteral("ok"), false);
        result.insert(
            QStringLiteral("error"),
            QStringLiteral("“%1” is a %2 file, but this media item is %3. Relink it to a file "
                           "of the same kind.")
                .arg(info.fileName(), MediaAsset::typeLabel(replacementType),
                     MediaAsset::typeLabel(existing->type)));
        return result;
    }

    MediaAsset asset = *existing;
    asset.filePath = info.absoluteFilePath();
    asset.name = info.fileName();
    asset.fileSize = info.size();
    asset.type = replacementType;
    asset.metadataReady = false;
    asset.probeError.clear();
    if (!project_->mediaBin()->updateAsset(asset)) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("The media item could not be updated."));
        return result;
    }
    if (cache_) {
        cache_->cancelJobs();
        for (const MediaAsset &otherAsset : project_->mediaBin()->assets()) {
            requestAssetCaches(otherAsset);
        }
    }
    if (settings_->probeMediaMetadata()) {
        probes_->probe(asset.id, asset.filePath);
    }
    if (playback_) {
        playback_->refresh();
    }
    announce(QStringLiteral("Relinked “%1”").arg(asset.name), QStringLiteral("success"));
    result.insert(QStringLiteral("ok"), true);
    return result;
}

QVariantMap ApplicationController::exportDefaults() const
{
    QVariantMap map = exportService_ ? exportService_->defaults() : QVariantMap();
    if (project_) {
        map.insert(QStringLiteral("width"), project_->settings()->width());
        map.insert(QStringLiteral("height"), project_->settings()->height());
        map.insert(QStringLiteral("fps"), project_->settings()->frameRate());
    }
    map.insert(QStringLiteral("includeAudio"), true);
    return map;
}

QVariantMap ApplicationController::startExport(const QVariantMap &options)
{
    if (!exportService_) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), QStringLiteral("Export is unavailable.")}};
    }
    return exportService_->start(options);
}

void ApplicationController::cancelExport()
{
    if (exportService_) {
        exportService_->cancel();
    }
}

QString ApplicationController::suggestedProjectPath(const QString &name,
                                                    const QString &directory) const
{
    const QString targetDirectory =
        directory.trimmed().isEmpty() ? settings_->defaultProjectDirectory() : directory.trimmed();
    return ProjectService::suggestFilePath(name, targetDirectory);
}

QUrl ApplicationController::toUrl(const QString &path) const
{
    if (path.trimmed().isEmpty()) {
        return {};
    }
    const QString absolute = QFileInfo(path).absoluteFilePath();
    QUrl url = QUrl::fromLocalFile(absolute);
    if (QFileInfo(absolute).isDir() && !url.path().endsWith(QLatin1Char('/'))) {
        url.setPath(url.path() + QLatin1Char('/'));
    }
    return url;
}

QString ApplicationController::toLocalPath(const QUrl &url) const
{
    return url.isLocalFile() ? url.toLocalFile() : QString();
}

QUrl ApplicationController::defaultFolderUrl() const
{
    QString path = QDir(settings_->defaultProjectDirectory()).absolutePath();
    while (!QDir(path).exists()) {
        QDir current(path);
        if (!current.cdUp()) {
            path = QDir::homePath();
            break;
        }
        path = current.absolutePath();
    }
    return toUrl(path);
}

QUrl ApplicationController::projectFolderUrl() const
{
    if (projects_->hasFilePath()) {
        return toUrl(QFileInfo(projects_->filePath()).absolutePath());
    }
    return defaultFolderUrl();
}

bool ApplicationController::fileExists(const QString &path) const
{
    return QFileInfo::exists(path);
}

void ApplicationController::revealInFileManager(const QString &path)
{
    const QFileInfo info(path);
    const QString directory = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    if (!QDir(directory).exists()) {
        setStatus(QStringLiteral("That folder no longer exists"), QStringLiteral("warning"));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(directory))) {
        setStatus(QStringLiteral("Could not open the file manager"), QStringLiteral("warning"));
    }
}

void ApplicationController::handleProbeFinished(const QString &assetId,
                                                const QVariantMap &metadata,
                                                const QString &error)
{
    if (!project_) {
        return;
    }
    const auto existing = project_->mediaBin()->assetById(assetId);
    if (!existing.has_value()) {
        return;
    }

    MediaAsset asset = *existing;
    if (!error.isEmpty()) {
        asset.metadataReady = true;
        asset.probeError = error;
        project_->mediaBin()->updateAsset(asset);
        return;
    }

    const int typeValue = metadata.value(QStringLiteral("type")).toInt();
    if (typeValue >= static_cast<int>(MediaType::Unknown)
        && typeValue <= static_cast<int>(MediaType::Image)) {
        const auto probedType = static_cast<MediaType>(typeValue);
        if (probedType != MediaType::Unknown) {
            asset.type = probedType;
        }
    }
    asset.durationMs = metadata.value(QStringLiteral("durationMs"), asset.durationMs).toLongLong();
    asset.width = metadata.value(QStringLiteral("width"), asset.width).toInt();
    asset.height = metadata.value(QStringLiteral("height"), asset.height).toInt();
    asset.frameRate = metadata.value(QStringLiteral("frameRate"), asset.frameRate).toDouble();
    asset.hasAudio = metadata.value(QStringLiteral("hasAudio"), asset.hasAudio).toBool();
    asset.videoCodec = metadata.value(QStringLiteral("videoCodec"), asset.videoCodec).toString();
    asset.audioCodec = metadata.value(QStringLiteral("audioCodec"), asset.audioCodec).toString();
    asset.audioSampleRate =
        metadata.value(QStringLiteral("audioSampleRate"), asset.audioSampleRate).toInt();
    asset.audioChannels =
        metadata.value(QStringLiteral("audioChannels"), asset.audioChannels).toInt();
    const qint64 probedSize = metadata.value(QStringLiteral("fileSize"), asset.fileSize).toLongLong();
    if (probedSize >= 0) {
        asset.fileSize = probedSize;
    }
    asset.metadataReady = true;
    asset.probeError.clear();
    project_->mediaBin()->updateAsset(asset);
    requestAssetCaches(asset);
    if (playback_) {
        playback_->refresh();
    }
}

void ApplicationController::probeMissingAssets()
{
    if (!project_ || !settings_->probeMediaMetadata()) {
        return;
    }
    for (const MediaAsset &asset : project_->mediaBin()->assets()) {
        if (!asset.metadataReady && asset.probeError.isEmpty()
            && QFileInfo::exists(asset.filePath)) {
            probes_->probe(asset.id, asset.filePath);
        }
    }
}

// ---------------------------------------------------------------------------
// Creative engine facade
// ---------------------------------------------------------------------------

QVariantMap ApplicationController::creativeResult(bool ok, const QString &error) const
{
    QVariantMap result;
    result.insert(QStringLiteral("ok"), ok);
    if (!error.isEmpty()) {
        result.insert(QStringLiteral("error"), error);
    }
    return result;
}

QString ApplicationController::assetIdForClip(const QString &clipId) const
{
    if (!timeline_) {
        return {};
    }
    const auto clip = timeline_->clipById(clipId);
    return clip.has_value() ? clip->assetId : QString();
}

QVariantMap ApplicationController::creativeCatalog() const
{
    QVariantMap catalog;
    catalog.insert(QStringLiteral("effects"), EffectRegistry::catalog());

    QVariantList transitions;
    for (const QString &type : TransitionProcessor::types()) {
        transitions.append(QVariantMap{{QStringLiteral("id"), type},
                                       {QStringLiteral("label"),
                                        TransitionProcessor::label(type)}});
    }
    catalog.insert(QStringLiteral("transitions"), transitions);

    QVariantList interpolations;
    for (const QString &key : interpolationKeys()) {
        interpolations.append(QVariantMap{{QStringLiteral("id"), key},
                                          {QStringLiteral("label"),
                                           key.left(1).toUpper() + key.mid(1)}});
    }
    catalog.insert(QStringLiteral("interpolations"), interpolations);

    QVariantList speedPresets;
    for (const QString &id : SpeedCurve::presetIds()) {
        speedPresets.append(QVariantMap{{QStringLiteral("id"), id},
                                        {QStringLiteral("label"), SpeedCurve::presetLabel(id)}});
    }
    catalog.insert(QStringLiteral("speedPresets"), speedPresets);
    catalog.insert(QStringLiteral("fonts"), TextRenderer::availableFamilies());
    catalog.insert(QStringLiteral("presets"), creativePresets());
    catalog.insert(QStringLiteral("maskShapes"),
                   QStringList{QStringLiteral("rectangle"), QStringLiteral("ellipse"),
                               QStringLiteral("polygon")});
    return catalog;
}

QVariantMap ApplicationController::creativeState(const QString &clipId) const
{
    if (!timeline_) {
        return creativeResult(false, QStringLiteral("No project is open."));
    }
    const auto clip = timeline_->clipById(clipId);
    if (!clip.has_value()) {
        return creativeResult(false, QStringLiteral("The clip no longer exists."));
    }
    QVariantMap result = creativeResult(true);
    result.insert(QStringLiteral("clipId"), clipId);
    result.insert(QStringLiteral("assetId"), clip->assetId);
    result.insert(QStringLiteral("creative"), clip->creative.toJson().toVariantMap());
    result.insert(QStringLiteral("durationFrames"), timeline_->clipDurationFrames(*clip));
    result.insert(QStringLiteral("fps"), timeline_->fps());
    result.insert(QStringLiteral("baseSpeed"), clip->speed);
    result.insert(QStringLiteral("effectiveSpeed"), timeline_->effectiveClipSpeed(*clip));
    return result;
}

QVariantMap ApplicationController::mutateCreative(
    const QString &clipId, const QString &command,
    const std::function<void(CreativeClip &)> &mutation)
{
    if (!timeline_) {
        return creativeResult(false, QStringLiteral("No project is open."));
    }
    const auto clip = timeline_->clipById(clipId);
    if (!clip.has_value()) {
        return creativeResult(false, QStringLiteral("The clip no longer exists."));
    }
    CreativeClip creative = clip->creative;
    mutation(creative);
    if (!timeline_->setClipCreative(clipId, creative,
                                    command.isEmpty() ? QStringLiteral("Edit clip") : command)) {
        return creativeResult(false, QStringLiteral("The clip is locked."));
    }
    emit creativeChanged();
    if (playback_) {
        playback_->refresh();
    }
    const auto updated = timeline_->clipById(clipId);
    QVariantMap result = creativeResult(true);
    result.insert(QStringLiteral("clipId"), clipId);
    result.insert(QStringLiteral("creative"), creative.toJson().toVariantMap());
    if (updated.has_value()) {
        result.insert(QStringLiteral("durationFrames"), timeline_->clipDurationFrames(*updated));
        result.insert(QStringLiteral("effectiveSpeed"), timeline_->effectiveClipSpeed(*updated));
    }
    return result;
}

QVariantMap ApplicationController::setCreative(const QString &clipId, const QVariantMap &creative,
                                               const QString &command)
{
    const CreativeClip parsed = CreativeClip::fromJson(QJsonObject::fromVariantMap(creative));
    return mutateCreative(clipId, command.isEmpty() ? QStringLiteral("Edit creative") : command,
                          [&parsed](CreativeClip &target) { target = parsed; });
}

QVariantMap ApplicationController::addCreativeEffect(const QString &clipId,
                                                     const QString &effectId)
{
    const EffectDefinition *definition = EffectRegistry::find(effectId);
    if (!definition) {
        return creativeResult(false,
                              QStringLiteral("Unknown effect “%1”.").arg(effectId));
    }
    const EffectInstance instance = EffectRegistry::create(effectId);
    return mutateCreative(clipId, QStringLiteral("Add effect"),
                          [&instance](CreativeClip &target) {
                              target.effects.append(instance);
                          });
}

QVariantMap ApplicationController::removeCreativeEffect(const QString &clipId,
                                                        const QString &instanceId)
{
    return mutateCreative(clipId, QStringLiteral("Remove effect"),
                          [&instanceId](CreativeClip &target) {
                              for (int i = target.effects.size() - 1; i >= 0; --i) {
                                  if (target.effects.at(i).id == instanceId) {
                                      target.effects.removeAt(i);
                                  }
                              }
                          });
}

QVariantMap ApplicationController::setCreativeEffectParameter(const QString &clipId,
                                                              const QString &instanceId,
                                                              const QString &parameter,
                                                              const QVariant &value)
{
    return mutateCreative(clipId, QStringLiteral("Change effect"),
                          [&instanceId, &parameter, &value](CreativeClip &target) {
                              for (EffectInstance &instance : target.effects) {
                                  if (instance.id == instanceId) {
                                      instance.parameters.insert(parameter, value);
                                  }
                              }
                          });
}

QVariantMap ApplicationController::setCreativeEffectEnabled(const QString &clipId,
                                                            const QString &instanceId,
                                                            bool enabled)
{
    return mutateCreative(clipId, enabled ? QStringLiteral("Enable effect")
                                          : QStringLiteral("Disable effect"),
                          [&instanceId, enabled](CreativeClip &target) {
                              for (EffectInstance &instance : target.effects) {
                                  if (instance.id == instanceId) {
                                      instance.enabled = enabled;
                                  }
                              }
                          });
}

QVariantList ApplicationController::creativePresets() const
{
    QVariantList list;
    for (const CreativePreset &preset : CreativePresets::all()) {
        list.append(QVariantMap{{QStringLiteral("id"), preset.id},
                                {QStringLiteral("name"), preset.name},
                                {QStringLiteral("category"), preset.category},
                                {QStringLiteral("builtIn"), preset.builtIn}});
    }
    return list;
}

QVariantMap ApplicationController::duplicateCreativeEffect(const QString &clipId,
                                                           const QString &instanceId)
{
    return mutateCreative(clipId, QStringLiteral("Duplicate effect"),
                          [&instanceId](CreativeClip &target) {
                              for (int i = 0; i < target.effects.size(); ++i) {
                                  if (target.effects.at(i).id != instanceId) {
                                      continue;
                                  }
                                  EffectInstance copy = target.effects.at(i);
                                  copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                                  target.effects.insert(i + 1, copy);
                                  return;
                              }
                          });
}

QVariantMap ApplicationController::moveCreativeEffect(const QString &clipId,
                                                      const QString &instanceId, int direction)
{
    return mutateCreative(clipId, QStringLiteral("Reorder effect"),
                          [&instanceId, direction](CreativeClip &target) {
                              int index = -1;
                              for (int i = 0; i < target.effects.size(); ++i) {
                                  if (target.effects.at(i).id == instanceId) {
                                      index = i;
                                      break;
                                  }
                              }
                              const int destination = index + direction;
                              if (index < 0 || destination < 0
                                  || destination >= target.effects.size()) {
                                  return;
                              }
                              target.effects.swapItemsAt(index, destination);
                          });
}

QVariantMap ApplicationController::resetCreativeEffect(const QString &clipId,
                                                       const QString &instanceId)
{
    return mutateCreative(clipId, QStringLiteral("Reset effect"),
                          [&instanceId](CreativeClip &target) {
                              for (EffectInstance &instance : target.effects) {
                                  if (instance.id != instanceId) {
                                      continue;
                                  }
                                  EffectInstance defaults =
                                      EffectRegistry::create(instance.effectId);
                                  defaults.id = instance.id;
                                  instance = defaults;
                                  return;
                              }
                          });
}

QVariantMap ApplicationController::addCreativeEffectInstance(const QString &clipId,
                                                            const QVariantMap &instance)
{
    EffectInstance parsed = EffectInstance::fromJson(QJsonObject::fromVariantMap(instance));
    if (!EffectRegistry::find(parsed.effectId)) {
        return creativeResult(false,
                              QStringLiteral("Unknown effect “%1”.").arg(parsed.effectId));
    }
    parsed.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return mutateCreative(clipId, QStringLiteral("Paste effect"),
                          [&parsed](CreativeClip &target) { target.effects.append(parsed); });
}

QVariantMap ApplicationController::applyCreativePreset(const QString &clipId,
                                                       const QString &presetId)
{
    const CreativePreset *preset = CreativePresets::find(presetId);
    if (!preset) {
        return creativeResult(false,
                              QStringLiteral("Unknown preset “%1”.").arg(presetId));
    }
    return mutateCreative(clipId, QStringLiteral("Apply preset"),
                          [preset](CreativeClip &target) {
                              CreativePresets::apply(target, *preset);
                          });
}

QVariantMap ApplicationController::setClipSpeedCurvePoints(const QString &clipId,
                                                           const QVariantList &points,
                                                           bool reverse)
{
    QVector<SpeedPoint> parsed;
    for (const QVariant &entry : points) {
        const QVariantMap map = entry.toMap();
        SpeedPoint point;
        point.time = std::clamp(map.value(QStringLiteral("time")).toDouble(), 0.0, 1.0);
        point.speed = std::clamp(map.value(QStringLiteral("speed")).toDouble(),
                                 0.05, 8.0);
        bool ok = false;
        point.interpolation = interpolationFromKey(
            map.value(QStringLiteral("interpolation")).toString(), &ok);
        if (!ok) {
            point.interpolation = Interpolation::Linear;
        }
        parsed.append(point);
    }
    if (parsed.isEmpty()) {
        return creativeResult(false, QStringLiteral("A speed curve needs at least one point."));
    }
    std::stable_sort(parsed.begin(), parsed.end(),
                     [](const SpeedPoint &a, const SpeedPoint &b) { return a.time < b.time; });
    return mutateCreative(clipId, QStringLiteral("Edit speed curve"),
                          [&parsed, reverse](CreativeClip &target) {
                              target.speed.enabled = true;
                              target.speed.reverse = reverse;
                              target.speed.points = parsed;
                          });
}

QVariantMap ApplicationController::setClipSpeedCurve(const QString &clipId,
                                                     const QString &presetId, double baseSpeed,
                                                     bool reverse)
{
    const double clamped = std::clamp(baseSpeed, 0.05, 8.0);
    return mutateCreative(clipId, QStringLiteral("Change speed"),
                          [&presetId, clamped, reverse](CreativeClip &target) {
                              if (presetId.isEmpty() || presetId == QLatin1String("constant")) {
                                  SpeedCurve curve;
                                  curve.enabled = true;
                                  curve.points = {SpeedPoint{0.0, clamped,
                                                             Interpolation::Linear},
                                                  SpeedPoint{1.0, clamped,
                                                             Interpolation::Linear}};
                                  curve.reverse = reverse;
                                  target.speed = curve;
                              } else {
                                  target.speed = SpeedCurve::preset(presetId);
                                  target.speed.reverse = reverse;
                              }
                          });
}

QVariantMap ApplicationController::setClipTransition(const QString &clipId, const QString &side,
                                                     const QString &type,
                                                     double durationFrames)
{
    if (!type.isEmpty() && !TransitionProcessor::types().contains(type)) {
        return creativeResult(false,
                              QStringLiteral("Unknown transition “%1”.").arg(type));
    }
    const double duration = std::max(0.0, durationFrames);
    return mutateCreative(clipId, type.isEmpty() ? QStringLiteral("Remove transition")
                                                 : QStringLiteral("Add transition"),
                          [&side, &type, duration](CreativeClip &target) {
                              TransitionDef transition;
                              transition.type = type;
                              transition.durationFrames = duration;
                              if (side == QLatin1String("in") || side == QLatin1String("both")) {
                                  target.transitionIn = transition;
                              }
                              if (side == QLatin1String("out") || side == QLatin1String("both")) {
                                  target.transitionOut = transition;
                              }
                              if (side.isEmpty() || side == QLatin1String("none")) {
                                  target.transitionIn = transition;
                                  target.transitionOut = transition;
                              }
                          });
}

QVariantMap ApplicationController::setClipText(const QString &clipId, const QVariantMap &text)
{
    const TextLayer layer = TextLayer::fromJson(QJsonObject::fromVariantMap(text));
    return mutateCreative(clipId, QStringLiteral("Edit text"),
                          [layer](CreativeClip &target) { target.text = layer; });
}

QVariantMap ApplicationController::setClipMask(const QString &clipId, const QVariantMap &mask)
{
    const MaskDef parsed = MaskDef::fromJson(QJsonObject::fromVariantMap(mask));
    return mutateCreative(clipId, QStringLiteral("Edit mask"),
                          [parsed](CreativeClip &target) { target.mask = parsed; });
}

QVariantMap ApplicationController::setClipTransform(const QString &clipId,
                                                    const QVariantMap &transform)
{
    const TransformState parsed =
        TransformState::fromJson(QJsonObject::fromVariantMap(transform));
    return mutateCreative(clipId, QStringLiteral("Edit transform"),
                          [parsed](CreativeClip &target) { target.transform = parsed; });
}

QVariantMap ApplicationController::setClipKeyframe(const QString &clipId, const QString &channel,
                                                   double frame, double value,
                                                   const QString &interpolation)
{
    bool ok = false;
    const Interpolation mode = interpolationFromKey(interpolation, &ok);
    const Interpolation resolved = ok ? mode : Interpolation::Linear;
    return mutateCreative(clipId, QStringLiteral("Add keyframe"),
                          [&channel, frame, value, resolved](CreativeClip &target) {
                              if (channel.isEmpty()) {
                                  return;
                              }
                              auto it = target.animations.find(channel);
                              if (it == target.animations.end()) {
                                  AnimatedValue animation;
                                  animation.animated = true;
                                  animation.defaultValue = value;
                                  target.animations.insert(channel, animation);
                                  it = target.animations.find(channel);
                              }
                              it.value().animated = true;
                              it.value().setKey(frame, value, resolved);
                          });
}

QVariantMap ApplicationController::moveClipKeyframe(const QString &clipId,
                                                    const QString &channel, double fromFrame,
                                                    double toFrame)
{
    if (!timeline_) {
        return creativeResult(false, QStringLiteral("No project is open."));
    }
    const auto clip = timeline_->clipById(clipId);
    if (!clip.has_value()) {
        return creativeResult(false, QStringLiteral("The clip no longer exists."));
    }
    const auto it = clip->creative.animations.constFind(channel);
    if (it == clip->creative.animations.constEnd()
        || it.value().indexAt(fromFrame) < 0) {
        return creativeResult(false, QStringLiteral("That keyframe no longer exists."));
    }
    const double destinationFrame = std::max(0.0, toFrame);
    return mutateCreative(clipId, QStringLiteral("Move keyframe"),
                          [&channel, fromFrame, destinationFrame](CreativeClip &target) {
                              auto animation = target.animations.find(channel);
                              if (animation == target.animations.end()) {
                                  return;
                              }
                              const int index = animation.value().indexAt(fromFrame);
                              if (index < 0) {
                                  return;
                              }
                              Keyframe key = animation.value().keys.at(index);
                              animation.value().keys.removeAt(index);
                              // Dropping onto an existing key replaces it
                              // instead of leaving two keys at one frame.
                              animation.value().removeKey(destinationFrame);
                              key.frame = destinationFrame;
                              animation.value().keys.append(key);
                              animation.value().sortKeys();
                          });
}

QVariantMap ApplicationController::removeClipKeyframe(const QString &clipId,
                                                      const QString &channel, double frame)
{
    return mutateCreative(clipId, QStringLiteral("Remove keyframe"),
                          [&channel, frame](CreativeClip &target) {
                              auto it = target.animations.find(channel);
                              if (it == target.animations.end()) {
                                  return;
                              }
                              it.value().removeKey(frame);
                              if (it.value().keys.isEmpty()) {
                                  target.animations.erase(it);
                              }
                          });
}

QVariantMap ApplicationController::clearClipAnimation(const QString &clipId,
                                                      const QString &channel)
{
    return mutateCreative(clipId, QStringLiteral("Clear animation"),
                          [&channel](CreativeClip &target) { target.animations.remove(channel); });
}

QVariantMap ApplicationController::saveCreativePreset(const QString &name,
                                                      const QString &category,
                                                      const QVariantMap &creative)
{
    QString error;
    QString createdId;
    if (!CreativePresets::saveUserPreset(name, category,
                                         QJsonObject::fromVariantMap(creative), &error,
                                         &createdId)) {
        return creativeResult(false, error);
    }
    emit creativeChanged();
    QVariantMap result = creativeResult(true);
    result.insert(QStringLiteral("presetId"), createdId);
    return result;
}

bool ApplicationController::deleteCreativePreset(const QString &presetId)
{
    QString error;
    if (!CreativePresets::deleteUserPreset(presetId, &error)) {
        announce(error, QStringLiteral("error"));
        return false;
    }
    emit creativeChanged();
    return true;
}

QVariantMap ApplicationController::exportCreativePreset(const QString &presetId,
                                                        const QUrl &url)
{
    const QString path = toLocalPath(url);
    if (path.isEmpty()) {
        return creativeResult(false, QStringLiteral("Choose a destination file."));
    }
    QString error;
    if (!CreativePresets::exportPreset(presetId, path, &error)) {
        return creativeResult(false, error);
    }
    QVariantMap result = creativeResult(true);
    result.insert(QStringLiteral("filePath"), path);
    return result;
}

QVariantMap ApplicationController::importCreativePreset(const QUrl &url)
{
    const QString path = toLocalPath(url);
    if (path.isEmpty()) {
        return creativeResult(false, QStringLiteral("Choose a preset file."));
    }
    QString error;
    QString createdId;
    if (!CreativePresets::importPreset(path, &error, &createdId)) {
        return creativeResult(false, error);
    }
    emit creativeChanged();
    QVariantMap result = creativeResult(true);
    result.insert(QStringLiteral("presetId"), createdId);
    return result;
}

QVariantMap ApplicationController::analyzeAudioBeats(const QString &assetId, double sensitivity)
{
    if (!project_ || !project_->mediaBin()) {
        return creativeResult(false, QStringLiteral("No project is open."));
    }
    const auto asset = project_->mediaBin()->assetById(assetId);
    if (!asset.has_value()) {
        return creativeResult(false, QStringLiteral("The media no longer exists."));
    }
    if (!asset->hasAudio && asset->type != MediaType::Audio) {
        return creativeResult(false, QStringLiteral("This media has no audio to analyse."));
    }
    const QString path = asset->filePath;
    const QString targetAsset = assetId;
    const double clamped = std::clamp(sensitivity, 0.0, 1.0);

    auto *watcher = new QFutureWatcher<QPair<BeatAnalysis, QString>>(this);
    connect(watcher, &QFutureWatcher<QPair<BeatAnalysis, QString>>::finished, this,
            [this, watcher, targetAsset] {
                const auto outcome = watcher->result();
                watcher->deleteLater();
                BeatAnalysis analysis = outcome.first;
                const QString error = outcome.second;
                if (!error.isEmpty()) {
                    announce(QStringLiteral("Beat analysis failed: %1").arg(error),
                             QStringLiteral("error"));
                    return;
                }
                analysis.assetId = targetAsset;
                if (project_) {
                    project_->setBeatAnalysis(targetAsset, analysis);
                }
                refreshBeatSnapFrames();
                emit beatsChanged();
                announce(QStringLiteral("Detected %1 beats at %2 BPM.")
                             .arg(analysis.markers.size())
                             .arg(analysis.bpm, 0, 'f', 1),
                         QStringLiteral("success"));
            });
    watcher->setFuture(QtConcurrent::run([path, clamped] {
        QString error;
        BeatAnalysis analysis = BeatAnalyzer::analyze(path, clamped, &error);
        return QPair<BeatAnalysis, QString>(analysis, error);
    }));

    QVariantMap result = creativeResult(true);
    result.insert(QStringLiteral("pending"), true);
    result.insert(QStringLiteral("assetId"), assetId);
    return result;
}

QVariantMap ApplicationController::clipBeats(const QString &clipId) const
{
    QVariantMap result = creativeResult(true);
    const QString assetId = assetIdForClip(clipId);
    result.insert(QStringLiteral("assetId"), assetId);
    if (!project_) {
        return result;
    }
    const auto it = project_->beats().constFind(assetId);
    if (it == project_->beats().constEnd()) {
        result.insert(QStringLiteral("bpm"), 0.0);
        result.insert(QStringLiteral("markers"), QVariantList());
        return result;
    }
    result.insert(QStringLiteral("bpm"), it.value().bpm);
    QVariantList markers;
    const double fps = timeline_ ? timeline_->fps() : 30.0;
    const auto clip = timeline_ ? timeline_->clipById(clipId) : std::nullopt;
    const qint64 durationFrames =
        clip.has_value() && timeline_ ? timeline_->clipDurationFrames(*clip) : 0;
    const qint64 sourceSpan = clip.has_value()
                                  ? std::max<qint64>(1, clip->sourceOutUs - clip->sourceInUs)
                                  : 1;
    for (const BeatMarker &marker : it.value().markers) {
        double outputFraction = 0.0;
        qint64 clipFrame = 0;
        if (clip.has_value()) {
            const double sourceFraction =
                std::clamp(static_cast<double>(marker.timeUs - clip->sourceInUs) / sourceSpan,
                           0.0, 1.0);
            outputFraction = clip->creative.speed.enabled
                                 ? clip->creative.speed.outputFractionForSourceFraction(
                                       sourceFraction)
                                 : sourceFraction;
            clipFrame = clip->startFrame
                        + static_cast<qint64>(std::llround(outputFraction * durationFrames));
        }
        markers.append(QVariantMap{
            {QStringLiteral("timeUs"), marker.timeUs},
            {QStringLiteral("strength"), marker.strength},
            {QStringLiteral("manual"), marker.manual},
            {QStringLiteral("frame"),
             static_cast<qint64>(std::llround(marker.timeUs / 1'000'000.0 * fps))},
            {QStringLiteral("clipFrame"), clipFrame},
            {QStringLiteral("outputFraction"), outputFraction},
        });
    }
    result.insert(QStringLiteral("markers"), markers);
    return result;
}

bool ApplicationController::clearClipBeats(const QString &clipId)
{
    if (!project_) {
        return false;
    }
    const QString assetId = assetIdForClip(clipId);
    if (assetId.isEmpty()) {
        return false;
    }
    project_->clearBeatAnalysis(assetId);
    refreshBeatSnapFrames();
    emit beatsChanged();
    return true;
}

} // namespace Veyra
