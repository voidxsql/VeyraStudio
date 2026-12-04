#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QThreadPool>

namespace Veyra {

/// Queues metadata probes on a small worker pool so the UI thread is never
/// blocked and memory use stays bounded on modest hardware.
class MediaProbeService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int activeProbes READ activeProbes NOTIFY activeProbesChanged)

public:
    explicit MediaProbeService(QObject *parent = nullptr);
    ~MediaProbeService() override;

    [[nodiscard]] int activeProbes() const { return active_ + queue_.size(); }

    void probe(const QString &assetId, const QString &filePath);

signals:
    void finished(const QString &assetId, const QVariantMap &metadata, const QString &error);
    void activeProbesChanged();

private:
    struct Job {
        QString assetId;
        QString filePath;
    };

    void startNext();

    static constexpr int kMaxConcurrentProbes = 2;

    QThreadPool pool_;
    QQueue<Job> queue_;
    int active_ = 0;
};

} // namespace Veyra
