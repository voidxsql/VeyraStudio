#pragma once

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QVector>

#include "creative/CreativeTypes.h"
#include "render/RenderPlan.h"

#include <atomic>
#include <memory>

class QTimer;
class QThread;

namespace Veyra {

class MediaBinModel;
class Timeline;

/// Real-time timeline playback. Video is decoded sequentially on one worker
/// thread and composited to the project canvas; audio is mixed from the same
/// timeline and streamed to ALSA on a second worker. All decoding happens off
/// the UI thread and both queues are bounded by the playback position.
class PlaybackEngine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(qint64 positionFrame READ positionFrame NOTIFY positionFrameChanged)
    Q_PROPERTY(qint64 durationFrames READ durationFrames NOTIFY durationChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)
    Q_PROPERTY(bool audioActive READ audioActive NOTIFY audioStateChanged)
    Q_PROPERTY(QString audioError READ audioError NOTIFY audioStateChanged)
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY qualityChanged)
    Q_PROPERTY(double masterVolume READ masterVolume WRITE setMasterVolume NOTIFY masterVolumeChanged)

public:
    explicit PlaybackEngine(QObject *parent = nullptr);
    ~PlaybackEngine() override;

    [[nodiscard]] bool playing() const { return playing_; }
    [[nodiscard]] qint64 positionFrame() const { return position_; }
    [[nodiscard]] qint64 durationFrames() const { return durationFrames_; }
    [[nodiscard]] bool hasFrame() const { return hasFrame_; }
    [[nodiscard]] bool audioActive() const { return audioActive_; }
    [[nodiscard]] QString audioError() const { return audioError_; }
    [[nodiscard]] int quality() const { return quality_; }
    [[nodiscard]] double masterVolume() const { return masterVolume_; }

    void setTimeline(Timeline *timeline, MediaBinModel *mediaBin, int canvasWidth,
                     int canvasHeight);
    void setQuality(int quality);
    void setMasterVolume(double volume);

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 frame);
    Q_INVOKABLE void step(int frames);
    Q_INVOKABLE void refresh();

signals:
    void playingChanged();
    void positionFrameChanged();
    void durationChanged();
    void hasFrameChanged();
    void audioStateChanged();
    void qualityChanged();
    void masterVolumeChanged();
    void frameImage(const QImage &image);

private:
    void rebuildPlan();
    void startPlaybackAt(qint64 frame);
    void stopAudio();
    void displayImage(const QImage &image);
    void tick();
    void updatePosition(qint64 frame);
    void setAudioActive(bool active, const QString &error = QString());

    Timeline *timeline_ = nullptr;
    MediaBinModel *mediaBin_ = nullptr;
    int canvasWidth_ = 1080;
    int canvasHeight_ = 1920;
    int quality_ = 1;
    double masterVolume_ = 1.0;

    RenderPlan renderPlan_;
    qint64 durationFrames_ = 0;

    QTimer *timer_ = nullptr;
    qint64 position_ = 0;
    qint64 playStartFrame_ = 0;
    qint64 elapsedAtStartMs_ = 0;
    bool playing_ = false;
    bool hasFrame_ = false;
    bool audioActive_ = false;
    QString audioError_;
    class VideoDecodeThread *videoThread_ = nullptr;
    class AudioMixThread *audioThread_ = nullptr;
    quint64 playbackGeneration_ = 0;
    friend class VideoDecodeThread;
    friend class AudioMixThread;
};

} // namespace Veyra
