#include "MediaCacheService.h"

#include "infrastructure/ffmpeg/MediaDecode.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

#include <cmath>

namespace Veyra {
namespace {

QString safeStem(const QString &assetId)
{
    QString stem = assetId;
    for (QChar &character : stem) {
        const ushort code = character.unicode();
        if (!(code == '-' || (code >= '0' && code <= '9') || (code >= 'a' && code <= 'z')
              || (code >= 'A' && code <= 'Z'))) {
            character = QLatin1Char('_');
        }
    }
    return stem;
}

bool writeImage(const QString &path, const QImage &image)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (!image.save(&file, "JPEG", 88)) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool writeWaveform(const QString &path, const QVector<float> &peaks)
{
    QJsonArray array;
    for (float peak : peaks) {
        array.append(static_cast<double>(std::round(peak * 10000.0) / 10000.0));
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const QByteArray data = QJsonDocument(array).toJson(QJsonDocument::Compact);
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

} // namespace

MediaCacheService::MediaCacheService(QObject *parent)
    : QObject(parent)
{
    pool_.setMaxThreadCount(kMaxConcurrentJobs);
    pool_.setExpiryTimeout(20000);
}

MediaCacheService::~MediaCacheService()
{
    ++generation_;
    queue_.clear();
    pool_.waitForDone();
}

QString MediaCacheService::cacheDirectory() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.cache/veyra-studio");
    }
    return base;
}

void MediaCacheService::ensureCacheDirectories()
{
    QDir().mkpath(cacheDirectory() + QStringLiteral("/thumbnails"));
    QDir().mkpath(cacheDirectory() + QStringLiteral("/waveforms"));
}

QString MediaCacheService::fingerprint(const QString &filePath) const
{
    const QFileInfo info(filePath);
    if (!info.exists()) {
        return QStringLiteral("missing");
    }
    return QStringLiteral("%1-%2")
        .arg(info.lastModified().toMSecsSinceEpoch())
        .arg(info.size());
}

QString MediaCacheService::thumbnailPath(const QString &assetId,
                                         const QString &filePath) const
{
    return cacheDirectory() + QStringLiteral("/thumbnails/") + safeStem(assetId)
           + QStringLiteral("-") + fingerprint(filePath) + QStringLiteral(".jpg");
}

QString MediaCacheService::waveformPath(const QString &assetId, const QString &filePath) const
{
    return cacheDirectory() + QStringLiteral("/waveforms/") + safeStem(assetId)
           + QStringLiteral("-") + fingerprint(filePath) + QStringLiteral(".json");
}

void MediaCacheService::requestThumbnail(const QString &assetId, const QString &filePath,
                                         MediaType type)
{
    if (assetId.isEmpty() || filePath.isEmpty()) {
        return;
    }
    ensureCacheDirectories();
    const QString path = thumbnailPath(assetId, filePath);
    const QFileInfo cached(path);
    if (cached.exists() && cached.size() > 0) {
        QMetaObject::invokeMethod(
            this, [this, assetId, path] { emit thumbnailReady(assetId, path); },
            Qt::QueuedConnection);
        return;
    }
    enqueue({assetId, filePath, type, Job::Kind::Thumbnail});
}

void MediaCacheService::requestWaveform(const QString &assetId, const QString &filePath)
{
    if (assetId.isEmpty() || filePath.isEmpty()) {
        return;
    }
    ensureCacheDirectories();
    const QString path = waveformPath(assetId, filePath);
    const QFileInfo cached(path);
    if (cached.exists() && cached.size() > 0) {
        QMetaObject::invokeMethod(
            this, [this, assetId, path] { emit waveformReady(assetId, path); },
            Qt::QueuedConnection);
        return;
    }
    enqueue({assetId, filePath, MediaType::Audio, Job::Kind::Waveform});
}

void MediaCacheService::enqueue(const Job &job)
{
    const QString key = job.assetId
                        + (job.kind == Job::Kind::Waveform ? QStringLiteral("|w")
                                                           : QStringLiteral("|t"));
    if (known_.contains(key)) {
        return;
    }
    known_.insert(key);
    queue_.enqueue(job);
    emit activeJobsChanged();
    startNext();
}

void MediaCacheService::startNext()
{
    while (active_ < kMaxConcurrentJobs && !queue_.isEmpty()) {
        const Job job = queue_.dequeue();
        ++active_;
        const quint64 generation = generation_;
        const QString key = job.assetId
                            + (job.kind == Job::Kind::Waveform ? QStringLiteral("|w")
                                                               : QStringLiteral("|t"));
        const QString cachePath =
            job.kind == Job::Kind::Waveform ? waveformPath(job.assetId, job.filePath)
                                            : thumbnailPath(job.assetId, job.filePath);

        auto *watcher = new QFutureWatcher<QPair<bool, QString>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this,
                [this, watcher, job, key, generation, cachePath] {
                    const QPair<bool, QString> result = watcher->result();
                    watcher->deleteLater();
                    --active_;
                    known_.remove(key);
                    if (generation != generation_) {
                        emit activeJobsChanged();
                        startNext();
                        return;
                    }
                    if (!result.first) {
                        emit jobFailed(job.assetId,
                                       job.kind == Job::Kind::Waveform ? QStringLiteral("waveform")
                                                                      : QStringLiteral("thumbnail"),
                                       result.second);
                    } else if (job.kind == Job::Kind::Waveform) {
                        emit waveformReady(job.assetId, cachePath);
                    } else {
                        emit thumbnailReady(job.assetId, cachePath);
                    }
                    emit activeJobsChanged();
                    startNext();
                });

        watcher->setFuture(QtConcurrent::run(&pool_, [job, cachePath, generation, this] {
            QPair<bool, QString> result;
            if (generation != generation_) {
                result.first = false;
                result.second = QStringLiteral("Cancelled.");
                return result;
            }
            if (job.kind == Job::Kind::Waveform) {
                QString error;
                const QVector<float> peaks = MediaDecode::waveform(job.filePath, 900, &error);
                if (peaks.isEmpty()) {
                    result.first = false;
                    result.second = error;
                    return result;
                }
                result.first = writeWaveform(cachePath, peaks);
                if (!result.first) {
                    result.second = QStringLiteral("Could not write the waveform cache.");
                }
                return result;
            }

            QString error;
            QImage image;
            if (job.type == MediaType::Image) {
                image = MediaDecode::imageThumbnail(job.filePath, 360, &error);
            } else {
                image = MediaDecode::videoThumbnail(job.filePath, 360, &error);
            }
            if (image.isNull()) {
                result.first = false;
                result.second = error.isEmpty()
                                    ? QStringLiteral("No thumbnail could be generated.")
                                    : error;
                return result;
            }
            result.first = writeImage(cachePath, image);
            if (!result.first) {
                result.second = QStringLiteral("Could not write the thumbnail cache.");
            }
            return result;
        }));
    }
}

void MediaCacheService::cancelJobs()
{
    ++generation_;
    queue_.clear();
    known_.clear();
    emit activeJobsChanged();
}

QVariantList MediaCacheService::loadWaveform(const QString &filePath) const
{
    QVariantList result;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return result;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isArray()) {
        return result;
    }
    for (const QJsonValue &value : document.array()) {
        result.append(value.toDouble());
    }
    return result;
}

} // namespace Veyra
