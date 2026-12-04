#include "MediaProbeService.h"

#include "infrastructure/ffmpeg/FFmpegProbe.h"

#include <QFutureWatcher>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>

namespace Veyra {

MediaProbeService::MediaProbeService(QObject *parent)
    : QObject(parent)
{
    pool_.setMaxThreadCount(kMaxConcurrentProbes);
    pool_.setExpiryTimeout(30000);
    FFmpegProbe::initialize();
}

MediaProbeService::~MediaProbeService()
{
    queue_.clear();
    pool_.waitForDone();
}

void MediaProbeService::probe(const QString &assetId, const QString &filePath)
{
    if (assetId.isEmpty() || filePath.isEmpty()) {
        return;
    }
    queue_.enqueue({assetId, filePath});
    emit activeProbesChanged();
    startNext();
}

void MediaProbeService::startNext()
{
    while (active_ < kMaxConcurrentProbes && !queue_.isEmpty()) {
        const Job job = queue_.dequeue();
        ++active_;

        const QString assetId = job.assetId;
        auto *watcher = new QFutureWatcher<ProbeResult>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, assetId] {
            const ProbeResult result = watcher->result();
            watcher->deleteLater();
            --active_;

            QVariantMap metadata;
            metadata.insert(QStringLiteral("type"), static_cast<int>(result.type));
            metadata.insert(QStringLiteral("durationMs"), result.durationMs);
            metadata.insert(QStringLiteral("width"), result.width);
            metadata.insert(QStringLiteral("height"), result.height);
            metadata.insert(QStringLiteral("frameRate"), result.frameRate);
            metadata.insert(QStringLiteral("hasAudio"), result.hasAudio);
            metadata.insert(QStringLiteral("videoCodec"), result.videoCodec);
            metadata.insert(QStringLiteral("audioCodec"), result.audioCodec);
            metadata.insert(QStringLiteral("audioSampleRate"), result.audioSampleRate);
            metadata.insert(QStringLiteral("audioChannels"), result.audioChannels);
            metadata.insert(QStringLiteral("fileSize"), result.fileSize);

            emit finished(assetId, metadata, result.ok ? QString() : result.error);
            emit activeProbesChanged();
            startNext();
        });

        const QString path = job.filePath;
        watcher->setFuture(QtConcurrent::run(&pool_, [path] {
            return FFmpegProbe::probe(path);
        }));
    }
}

} // namespace Veyra
