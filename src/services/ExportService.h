#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>

class QThread;

namespace Veyra {

class MediaBinModel;
class Timeline;

/// A real FFmpeg export of the timeline. The service snapshots the document
/// into a RenderPlan on the calling thread, then renders and encodes on a
/// worker. Preview and export share the same plan and compositor, so the file
/// matches what the editor shows.
class ExportService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString outputPath READ outputPath NOTIFY outputPathChanged)
    Q_PROPERTY(qint64 renderedFrames READ renderedFrames NOTIFY progressChanged)
    Q_PROPERTY(qint64 totalFrames READ totalFrames NOTIFY progressChanged)
    Q_PROPERTY(double encodingFps READ encodingFps NOTIFY progressChanged)
    Q_PROPERTY(qint64 estimatedRemainingMs READ estimatedRemainingMs NOTIFY progressChanged)

public:
    explicit ExportService(QObject *parent = nullptr);
    ~ExportService() override;

    void setSource(Timeline *timeline, MediaBinModel *mediaBin);

    [[nodiscard]] bool exporting() const { return exporting_; }
    [[nodiscard]] double progress() const { return progress_; }
    [[nodiscard]] QString status() const { return status_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QString outputPath() const { return outputPath_; }
    [[nodiscard]] qint64 renderedFrames() const { return renderedFrames_; }
    [[nodiscard]] qint64 totalFrames() const { return totalFrames_; }
    [[nodiscard]] double encodingFps() const { return encodingFps_; }
    [[nodiscard]] qint64 estimatedRemainingMs() const { return estimatedRemainingMs_; }

    /// Defaults derived from the open project. The interface starts from these
    /// and may override any of them.
    Q_INVOKABLE QVariantMap defaults() const;

    /// Ready-made export targets for the platforms people publish to. Each
    /// entry carries the resolution, frame rate (0 = match the project) and
    /// quality key so the dialog can fill every control at once.
    Q_INVOKABLE QVariantList platformPresets() const;

    /// Starts an export. Returns immediately with {ok, error}. `options` may
    /// contain outputPath, width, height, fps, quality, crf, videoBitrateKbps,
    /// audioBitrateKbps, includeAudio, startFrame and endFrame.
    Q_INVOKABLE QVariantMap start(const QVariantMap &options);

    Q_INVOKABLE void cancel();

signals:
    void exportingChanged();
    void progressChanged();
    void statusChanged();
    void errorChanged();
    void outputPathChanged();
    void finished(bool ok, const QString &error, const QString &outputPath);

private:
    void onJobProgress(qint64 done, qint64 total, double fps);
    void onJobFinished(bool ok, const QString &error, const QString &outputPath);
    void setExporting(bool exporting);
    void setStatus(const QString &status);

    Timeline *timeline_ = nullptr;
    MediaBinModel *mediaBin_ = nullptr;
    class ExportJob *job_ = nullptr;
    std::atomic_bool cancelled_{false};
    bool exporting_ = false;
    double progress_ = 0.0;
    QString status_;
    QString error_;
    QString outputPath_;
    qint64 renderedFrames_ = 0;
    qint64 totalFrames_ = 0;
    double encodingFps_ = 0.0;
    qint64 estimatedRemainingMs_ = -1;
};

} // namespace Veyra
