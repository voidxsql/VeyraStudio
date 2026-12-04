#pragma once

#include "core/MediaAsset.h"

#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QThreadPool>
#include <QVariantList>

namespace Veyra {

/// Background cache for media thumbnails and audio waveforms. Files live in the
/// application cache, never inside the project document. Jobs are bounded by a
/// small pool and can be invalidated when the project changes.
class MediaCacheService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int activeJobs READ activeJobs NOTIFY activeJobsChanged)

public:
    explicit MediaCacheService(QObject *parent = nullptr);
    ~MediaCacheService() override;

    [[nodiscard]] int activeJobs() const { return active_ + queue_.size(); }

    void requestThumbnail(const QString &assetId, const QString &filePath, MediaType type);
    void requestWaveform(const QString &assetId, const QString &filePath);
    void cancelJobs();

    [[nodiscard]] QString thumbnailPath(const QString &assetId, const QString &filePath) const;
    [[nodiscard]] QString waveformPath(const QString &assetId, const QString &filePath) const;
    [[nodiscard]] QVariantList loadWaveform(const QString &filePath) const;

signals:
    void thumbnailReady(const QString &assetId, const QString &path);
    void waveformReady(const QString &assetId, const QString &path);
    void jobFailed(const QString &assetId, const QString &kind, const QString &error);
    void activeJobsChanged();

private:
    struct Job {
        enum class Kind { Thumbnail, Waveform };
        QString assetId;
        QString filePath;
        MediaType type = MediaType::Unknown;
        Kind kind = Kind::Thumbnail;
    };

    void enqueue(const Job &job);
    void startNext();
    void ensureCacheDirectories();
    [[nodiscard]] QString cacheDirectory() const;
    [[nodiscard]] QString fingerprint(const QString &filePath) const;

    static constexpr int kMaxConcurrentJobs = 2;

    QThreadPool pool_;
    QQueue<Job> queue_;
    QSet<QString> known_;
    int active_ = 0;
    quint64 generation_ = 0;
};

} // namespace Veyra
