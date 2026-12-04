#include "PlaybackEngine.h"

#include "AudioMixer.h"

#include "render/TimelineRenderer.h"

#include "core/MediaAsset.h"
#include "creative/CreativeTypes.h"
#include "infrastructure/ffmpeg/FFmpegProbe.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"

#include <QDateTime>
#include <QMutex>
#include <QThread>
#include <QTimer>
#include <QWaitCondition>

#include <algorithm>
#include <cmath>
#include <memory>

#include <dlfcn.h>

namespace Veyra {
namespace {

constexpr int kAudioBlockSamples = 1024;

} // namespace

/// Decodes and composites timeline frames on a worker. The renderer is shared
/// with export, so the preview and the file draw the same plan with the same
/// compositor; this thread only owns pacing and frame delivery.
class VideoDecodeThread : public QThread
{
    Q_OBJECT

public:
    struct Job {
        RenderPlan plan;
        qint64 startFrame = 0;
        qint64 endFrame = 0;
        QSize canvas;
        bool playing = false;
        quint64 serial = 0;
    };

    explicit VideoDecodeThread(QObject *parent = nullptr)
        : QThread(parent)
    {
    }

    ~VideoDecodeThread() override { shutdown(); }

    void submit(const Job &job)
    {
        QMutexLocker locker(&mutex_);
        job_ = job;
        hasJob_ = true;
        serial_.store(job.serial);
        wake_.wakeAll();
    }

    void setDisplayFrame(qint64 frame) { displayFrame_.store(frame); }

    void shutdown()
    {
        {
            QMutexLocker locker(&mutex_);
            quitting_ = true;
            serial_.store(serial_.load() + 1);
            wake_.wakeAll();
        }
        wait();
    }

signals:
    void frameDecoded(const QImage &image, qint64 timelineFrame);

protected:
    void run() override
    {
        while (true) {
            Job job;
            {
                QMutexLocker locker(&mutex_);
                while (!hasJob_ && !quitting_) {
                    wake_.wait(&mutex_);
                }
                if (quitting_) {
                    return;
                }
                job = job_;
                hasJob_ = false;
            }
            decodeJob(job);
        }
    }

private:
    bool serialValid(quint64 serial) const { return serial_.load() == serial; }

    void pace(const Job &job, qint64 frame) const
    {
        if (!job.playing) {
            return;
        }
        while (serialValid(job.serial) && frame > displayFrame_.load() + 6) {
            QThread::msleep(2);
        }
    }

    void decodeJob(const Job &job)
    {
        if (!job.playing) {
            const QImage image = session_.render(job.plan, job.startFrame, job.canvas);
            if (serialValid(job.serial) && !image.isNull()) {
                emit frameDecoded(image, job.startFrame);
            }
            return;
        }
        for (qint64 frame = job.startFrame; frame < job.endFrame && serialValid(job.serial);
             ++frame) {
            pace(job, frame);
            const QImage image = session_.render(job.plan, frame, job.canvas);
            if (!serialValid(job.serial)) {
                return;
            }
            if (!image.isNull()) {
                emit frameDecoded(image, frame);
            }
        }
    }

    RenderSession session_{96};
    QMutex mutex_;
    QWaitCondition wake_;
    Job job_;
    bool hasJob_ = false;
    bool quitting_ = false;
    std::atomic<quint64> serial_{0};
    std::atomic<qint64> displayFrame_{0};
};

// ---------------------------------------------------------------------------
// ALSA output (dynamically loaded so the application has no hard dependency)
// ---------------------------------------------------------------------------

namespace {

struct AlsaApi {
    void *library = nullptr;
    int (*pcmOpen)(void **, const char *, int, int) = nullptr;
    int (*setParams)(void *, int, int, unsigned int, unsigned int, int, unsigned int) = nullptr;
    long (*writei)(void *, const void *, unsigned long) = nullptr;
    int (*recover)(void *, int, int) = nullptr;
    int (*drain)(void *) = nullptr;
    int (*drop)(void *) = nullptr;
    int (*prepare)(void *) = nullptr;
    int (*delay)(void *, long *) = nullptr;
    int (*close)(void *) = nullptr;

    bool load()
    {
        library = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!library) {
            return false;
        }
        pcmOpen = reinterpret_cast<decltype(pcmOpen)>(dlsym(library, "snd_pcm_open"));
        setParams = reinterpret_cast<decltype(setParams)>(dlsym(library, "snd_pcm_set_params"));
        writei = reinterpret_cast<decltype(writei)>(dlsym(library, "snd_pcm_writei"));
        recover = reinterpret_cast<decltype(recover)>(dlsym(library, "snd_pcm_recover"));
        drain = reinterpret_cast<decltype(drain)>(dlsym(library, "snd_pcm_drain"));
        drop = reinterpret_cast<decltype(drop)>(dlsym(library, "snd_pcm_drop"));
        prepare = reinterpret_cast<decltype(prepare)>(dlsym(library, "snd_pcm_prepare"));
        delay = reinterpret_cast<decltype(delay)>(dlsym(library, "snd_pcm_delay"));
        close = reinterpret_cast<decltype(close)>(dlsym(library, "snd_pcm_close"));
        return pcmOpen && setParams && writei && recover && close;
    }
};

constexpr int kStreamPlayback = 0;
constexpr int kPcmFormatS16LE = 2;
constexpr int kPcmAccessRwInterleaved = 3;

class AlsaOutput
{
public:
    ~AlsaOutput() { close(); }

    bool open(int sampleRate, int channels, QString *error)
    {
        api_ = std::make_unique<AlsaApi>();
        if (!api_->load()) {
            if (error) {
                *error = QStringLiteral("ALSA is not available on this system.");
            }
            return false;
        }
        if (api_->pcmOpen(&pcm_, "default", kStreamPlayback, 0) < 0) {
            if (error) {
                *error = QStringLiteral("No audio output device could be opened.");
            }
            return false;
        }
        if (api_->setParams(pcm_, kPcmFormatS16LE, kPcmAccessRwInterleaved,
                            static_cast<unsigned int>(channels),
                            static_cast<unsigned int>(sampleRate), 1, 150'000)
            < 0) {
            if (error) {
                *error = QStringLiteral("The audio device rejected the playback format.");
            }
            close();
            return false;
        }
        channels_ = channels;
        return true;
    }

    bool write(const int16_t *samples, int frames, QString *error)
    {
        if (!pcm_) {
            return false;
        }
        int written = 0;
        while (written < frames) {
            const long result =
                api_->writei(pcm_, samples + static_cast<qint64>(written) * channels_,
                             static_cast<unsigned long>(frames - written));
            if (result < 0) {
                const int recovered = api_->recover(pcm_, static_cast<int>(result), 1);
                if (recovered < 0) {
                    if (error) {
                        *error = QStringLiteral("Audio playback failed.");
                    }
                    return false;
                }
                continue;
            }
            written += static_cast<int>(result);
        }
        return true;
    }

    /// Drops everything queued in the device buffer so a seek does not replay
    /// stale audio from before the new position.
    void flush()
    {
        if (!pcm_ || !api_) {
            return;
        }
        if (api_->drop) {
            api_->drop(pcm_);
        }
        if (api_->prepare) {
            api_->prepare(pcm_);
        }
    }

    [[nodiscard]] qint64 delayFrames() const
    {
        if (!pcm_ || !api_ || !api_->delay) {
            return 0;
        }
        long delay = 0;
        if (api_->delay(pcm_, &delay) < 0) {
            return 0;
        }
        return std::max<long>(0, delay);
    }

    void close()
    {
        if (pcm_ && api_ && api_->drain) {
            api_->drain(pcm_);
        }
        if (pcm_ && api_ && api_->close) {
            api_->close(pcm_);
        }
        pcm_ = nullptr;
    }

private:
    std::unique_ptr<AlsaApi> api_;
    void *pcm_ = nullptr;
    int channels_ = 2;
};

// ---------------------------------------------------------------------------
// Audio mixing thread
// ---------------------------------------------------------------------------

} // namespace

class AudioMixThread : public QThread
{
    Q_OBJECT

public:
    struct Job {
        QVector<AudioMixSource> sources;
        qint64 startFrame = 0;
        qint64 endFrame = 0;
        double fps = 30.0;
        int sampleRate = 48'000;
    };

    explicit AudioMixThread(QObject *parent = nullptr)
        : QThread(parent)
    {
    }

    ~AudioMixThread() override
    {
        stop();
    }

    /// Starts playback of `job`. The device is opened once and stays open for
    /// the lifetime of the thread so seeks and edits never reopen ALSA.
    void startJob(const Job &job)
    {
        {
            QMutexLocker locker(&mutex_);
            job_ = job;
            stopping_ = false;
            reconfigure_ = true;
            seekRequest_ = sampleForFrame(job, job.startFrame);
            positionUs_.store(static_cast<qint64>(
                static_cast<double>(seekRequest_) / job.sampleRate * 1'000'000.0));
            wake_.wakeAll();
        }
        if (!isRunning()) {
            start();
        }
    }

    /// Changes the mix plan while playback continues. The mixer is rebuilt only
    /// when the set of audible sources actually changed.
    void updateJob(const Job &job)
    {
        QMutexLocker locker(&mutex_);
        if (!samePlan(job_, job)) {
            job_ = job;
            reconfigure_ = true;
        }
    }

    /// Moves the mixer to `frame` without tearing down the audio device. The
    /// device buffer is dropped so stale audio is never heard after the seek.
    void seek(qint64 frame)
    {
        QMutexLocker locker(&mutex_);
        seekRequest_ = sampleForFrame(job_, frame);
        positionUs_.store(static_cast<qint64>(
            static_cast<double>(seekRequest_) / job_.sampleRate * 1'000'000.0));
        wake_.wakeAll();
    }

    /// Live output gain applied after the per-clip mix, so the master volume
    /// changes take effect without rebuilding the mixer or reopening the device.
    void setMasterVolume(float volume)
    {
        masterVolume_.store(std::clamp(volume, 0.0f, 2.0f));
    }

    void stop()
    {
        {
            QMutexLocker locker(&mutex_);
            stopping_ = true;
            wake_.wakeAll();
        }
        if (isRunning()) {
            wait();
        }
    }

    [[nodiscard]] qint64 positionUs() const { return positionUs_.load(); }

signals:
    void audioOpened(bool ok, const QString &error);

protected:
    void run() override
    {
        Job job;
        {
            QMutexLocker locker(&mutex_);
            job = job_;
        }

        AlsaOutput output;
        QString error;
        if (!output.open(job.sampleRate, 2, &error)) {
            emit audioOpened(false, error);
            return;
        }
        emit audioOpened(true, QString());

        int rate = job.sampleRate;
        AudioMixer mixer;
        bool configured = false;
        qint64 blockStart = 0;

        QVector<float> mix(kAudioBlockSamples * 2);
        QVector<int16_t> pcm(kAudioBlockSamples * 2);

        while (true) {
            bool reconfig = false;
            qint64 seekSample = -1;
            {
                QMutexLocker locker(&mutex_);
                if (stopping_) {
                    break;
                }
                if (reconfigure_) {
                    job = job_;
                    reconfigure_ = false;
                    reconfig = true;
                }
                if (seekRequest_ >= 0) {
                    seekSample = seekRequest_;
                    seekRequest_ = -1;
                }
            }

            if (reconfig) {
                if (job.sampleRate != rate) {
                    output.close();
                    QString reopenError;
                    if (!output.open(job.sampleRate, 2, &reopenError)) {
                        emit audioOpened(false, reopenError);
                        break;
                    }
                    rate = job.sampleRate;
                }
                mixer.configure(job.sources, job.fps, rate);
                configured = true;
                seekSample = sampleForFrame(job, job.startFrame);
            }

            if (seekSample >= 0) {
                blockStart = seekSample;
                mixer.reset();
                output.flush();
            }

            if (!configured) {
                QMutexLocker locker(&mutex_);
                wake_.wait(&mutex_, 25);
                continue;
            }

            const qint64 endSample = static_cast<qint64>(std::llround(
                static_cast<double>(job.endFrame) / job.fps * rate));
            if (blockStart >= endSample) {
                positionUs_.store(static_cast<qint64>(
                    static_cast<double>(endSample) / rate * 1'000'000.0));
                QMutexLocker locker(&mutex_);
                if (!stopping_ && seekRequest_ < 0 && !reconfigure_) {
                    wake_.wait(&mutex_, 25);
                }
                continue;
            }

            mixer.mix(blockStart, kAudioBlockSamples, mix.data());
            const float master = masterVolume_.load();
            for (int i = 0; i < kAudioBlockSamples * 2; ++i) {
                const float sample = std::clamp(mix[i] * master, -1.0f, 1.0f);
                pcm[i] = static_cast<int16_t>(std::lround(sample * 32767.0f));
            }
            QString writeError;
            if (!output.write(pcm.constData(), kAudioBlockSamples, &writeError)) {
                emit audioOpened(false, writeError);
                break;
            }
            blockStart += kAudioBlockSamples;

            // Report the sample the device is currently presenting, not the one
            // that was just queued. Video follows this clock.
            const qint64 presented = std::max<qint64>(0, blockStart - output.delayFrames());
            positionUs_.store(static_cast<qint64>(
                static_cast<double>(presented) / rate * 1'000'000.0));
        }
        output.close();
    }

private:
    [[nodiscard]] static qint64 sampleForFrame(const Job &job, qint64 frame)
    {
        if (job.sampleRate <= 0 || job.fps <= 0.0) {
            return 0;
        }
        return static_cast<qint64>(std::llround(frame / job.fps * job.sampleRate));
    }

    static bool samePlan(const Job &a, const Job &b)
    {
        if (a.sources.size() != b.sources.size() || !qFuzzyCompare(a.fps, b.fps)
            || a.sampleRate != b.sampleRate || a.endFrame != b.endFrame) {
            return false;
        }
        for (int i = 0; i < a.sources.size(); ++i) {
            const auto &left = a.sources.at(i);
            const auto &right = b.sources.at(i);
            if (left.clipId != right.clipId || left.path != right.path
                || left.startFrame != right.startFrame || left.endFrame != right.endFrame
                || left.sourceInUs != right.sourceInUs
                || left.sourceOutUs != right.sourceOutUs
                || !qFuzzyCompare(left.speed, right.speed)
                || !qFuzzyCompare(left.volume, right.volume)
                || !qFuzzyCompare(left.fadeInSeconds, right.fadeInSeconds)
                || !qFuzzyCompare(left.fadeOutSeconds, right.fadeOutSeconds)
                || !qFuzzyCompare(left.noiseReduction, right.noiseReduction)) {
                return false;
            }
        }
        return true;
    }

    Job job_;
    mutable QMutex mutex_;
    QWaitCondition wake_;
    bool stopping_ = false;
    bool reconfigure_ = false;
    qint64 seekRequest_ = -1;
    std::atomic<float> masterVolume_{1.0f};
    std::atomic<qint64> positionUs_{0};
};

// ---------------------------------------------------------------------------
// PlaybackEngine
// ---------------------------------------------------------------------------

PlaybackEngine::PlaybackEngine(QObject *parent)
    : QObject(parent)
    , timer_(new QTimer(this))
{
    FFmpegProbe::initialize();
    timer_->setInterval(16);
    timer_->setTimerType(Qt::PreciseTimer);
    connect(timer_, &QTimer::timeout, this, &PlaybackEngine::tick);
    videoThread_ = new VideoDecodeThread(this);
    connect(videoThread_, &VideoDecodeThread::frameDecoded, this,
            [this](const QImage &image, qint64 frame) {
                if (frame > position_ + 8 || frame + 8 < position_) {
                    return;
                }
                displayImage(image);
            });
    videoThread_->start();
}

PlaybackEngine::~PlaybackEngine()
{
    timer_->stop();
    stopAudio();
    if (videoThread_) {
        videoThread_->shutdown();
    }
}

void PlaybackEngine::setTimeline(Timeline *timeline, MediaBinModel *mediaBin, int canvasWidth,
                                 int canvasHeight)
{
    timeline_ = timeline;
    mediaBin_ = mediaBin;
    canvasWidth_ = std::max(16, canvasWidth);
    canvasHeight_ = std::max(16, canvasHeight);
    rebuildPlan();
    position_ = std::min(position_, durationFrames_);
    emit durationChanged();
    emit positionFrameChanged();
    refresh();
}

void PlaybackEngine::setQuality(int quality)
{
    quality = std::clamp(quality, 0, 2);
    if (quality == quality_) {
        return;
    }
    quality_ = quality;
    emit qualityChanged();
    refresh();
}

void PlaybackEngine::setMasterVolume(double volume)
{
    volume = std::clamp(volume, 0.0, 2.0);
    if (qFuzzyCompare(volume + 1.0, masterVolume_ + 1.0)) {
        return;
    }
    masterVolume_ = volume;
    if (audioThread_) {
        audioThread_->setMasterVolume(static_cast<float>(volume));
    }
    emit masterVolumeChanged();
}

void PlaybackEngine::rebuildPlan()
{
    durationFrames_ = timeline_ ? timeline_->durationFrames() : 0;
    if (!timeline_ || !mediaBin_) {
        renderPlan_ = RenderPlan();
        return;
    }
    renderPlan_ = RenderPlanner::build(*timeline_, *mediaBin_,
                                       QSize(canvasWidth_, canvasHeight_));
    if (renderPlan_.durationFrames > durationFrames_) {
        durationFrames_ = renderPlan_.durationFrames;
    }
}

void PlaybackEngine::play()
{
    if (playing_ || durationFrames_ <= 0) {
        return;
    }
    if (position_ >= durationFrames_) {
        position_ = 0;
    }
    playing_ = true;
    emit playingChanged();
    startPlaybackAt(position_);
    timer_->start();
}

void PlaybackEngine::pause()
{
    if (!playing_) {
        return;
    }
    playing_ = false;
    timer_->stop();
    stopAudio();
    emit playingChanged();
    if (videoThread_) {
        VideoDecodeThread::Job job;
        job.plan = renderPlan_;
        job.startFrame = position_;
        job.endFrame = durationFrames_;
        const double scale = quality_ == 0 ? 1.0 : quality_ == 1 ? 0.5 : 0.25;
        job.canvas = QSize(std::max(2, static_cast<int>(canvasWidth_ * scale)),
                           std::max(2, static_cast<int>(canvasHeight_ * scale)));
        job.playing = false;
        job.serial = ++playbackGeneration_;
        videoThread_->submit(job);
    }
}

void PlaybackEngine::toggle()
{
    if (playing_) {
        pause();
    } else {
        play();
    }
}

void PlaybackEngine::stop()
{
    const bool wasPlaying = playing_;
    if (wasPlaying) {
        pause();
    }
    seek(0);
}

void PlaybackEngine::seek(qint64 frame)
{
    frame = std::clamp<qint64>(frame, 0, durationFrames_);
    if (!playing_ && frame == position_ && hasFrame_) {
        return;
    }
    updatePosition(frame);
    if (!playing_) {
        displayImage(QImage());
    }
    if (playing_) {
        startPlaybackAt(frame);
    } else if (videoThread_) {
        VideoDecodeThread::Job job;
        job.plan = renderPlan_;
        job.startFrame = frame;
        job.endFrame = durationFrames_;
        const double scale = quality_ == 0 ? 1.0 : quality_ == 1 ? 0.5 : 0.25;
        job.canvas = QSize(std::max(2, static_cast<int>(canvasWidth_ * scale)),
                           std::max(2, static_cast<int>(canvasHeight_ * scale)));
        job.playing = false;
        job.serial = ++playbackGeneration_;
        videoThread_->submit(job);
    }
}

void PlaybackEngine::step(int frames)
{
    if (playing_) {
        pause();
    }
    seek(position_ + frames);
}

void PlaybackEngine::refresh()
{
    if (!playing_) {
        // Invalidate the paused frame so edits and quality changes are shown
        // immediately instead of leaving a stale image on screen.
        displayImage(QImage());
    }
    rebuildPlan();
    if (playing_) {
        startPlaybackAt(position_);
    } else {
        seek(position_);
    }
}

void PlaybackEngine::startPlaybackAt(qint64 frame)
{
    position_ = std::clamp<qint64>(frame, 0, durationFrames_);
    playStartFrame_ = position_;
    elapsedAtStartMs_ = QDateTime::currentMSecsSinceEpoch();
    emit positionFrameChanged();

    if (videoThread_) {
        VideoDecodeThread::Job job;
        job.plan = renderPlan_;
        job.startFrame = position_;
        job.endFrame = durationFrames_;
        const double scale = quality_ == 0 ? 1.0 : quality_ == 1 ? 0.5 : 0.25;
        job.canvas = QSize(std::max(2, static_cast<int>(canvasWidth_ * scale)),
                           std::max(2, static_cast<int>(canvasHeight_ * scale)));
        job.playing = true;
        job.serial = ++playbackGeneration_;
        videoThread_->setDisplayFrame(position_);
        videoThread_->submit(job);
    }

    const double fps = timeline_ ? timeline_->fps() : 30.0;
    const int sampleRate = timeline_ ? timeline_->audioSampleRate() : 48'000;
    if (renderPlan_.audio.isEmpty() || !timeline_) {
        stopAudio();
        setAudioActive(false, QString());
        return;
    }

    AudioMixThread::Job audioJob{renderPlan_.audio, position_, durationFrames_, fps, sampleRate};
    if (audioThread_ && audioThread_->isRunning()) {
        // Reuse the live device: apply the new plan and jump the mixer to the
        // requested frame. No thread restart and no reopen.
        audioThread_->updateJob(audioJob);
        audioThread_->seek(position_);
        setAudioActive(true, QString());
        return;
    }

    if (audioThread_) {
        audioThread_->stop();
        delete audioThread_;
        audioThread_ = nullptr;
    }
    audioThread_ = new AudioMixThread(this);
    audioThread_->setMasterVolume(static_cast<float>(masterVolume_));
    connect(audioThread_, &AudioMixThread::audioOpened, this,
            [this](bool ok, const QString &error) {
                setAudioActive(ok, ok ? QString() : error);
            });
    audioThread_->startJob(audioJob);
    setAudioActive(true, QString());
}

void PlaybackEngine::stopAudio()
{
    if (audioThread_) {
        auto *thread = audioThread_;
        audioThread_ = nullptr;
        thread->stop();
        thread->deleteLater();
    }
    setAudioActive(false, QString());
}

void PlaybackEngine::tick()
{
    if (!playing_) {
        return;
    }
    qint64 frame = position_;
    if (audioThread_ && audioActive_) {
        const qint64 us = audioThread_->positionUs();
        const double fps = timeline_ ? timeline_->fps() : 30.0;
        frame = static_cast<qint64>(std::llround(us / 1'000'000.0 * fps));
    } else {
        const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - elapsedAtStartMs_;
        const double fps = timeline_ ? timeline_->fps() : 30.0;
        frame = playStartFrame_ + static_cast<qint64>(std::llround(elapsed / 1000.0 * fps));
    }
    frame = std::clamp<qint64>(frame, 0, durationFrames_);
    if (videoThread_) {
        videoThread_->setDisplayFrame(frame);
    }
    updatePosition(frame);
    if (frame >= durationFrames_ && durationFrames_ > 0) {
        pause();
        updatePosition(durationFrames_);
    }
}

void PlaybackEngine::updatePosition(qint64 frame)
{
    frame = std::clamp<qint64>(frame, 0, durationFrames_);
    if (frame == position_) {
        return;
    }
    position_ = frame;
    emit positionFrameChanged();
}

void PlaybackEngine::displayImage(const QImage &image)
{
    const bool visible = !image.isNull();
    if (visible != hasFrame_) {
        hasFrame_ = visible;
        emit hasFrameChanged();
    }
    emit frameImage(image);
}

void PlaybackEngine::setAudioActive(bool active, const QString &error)
{
    if (active == audioActive_ && error == audioError_) {
        return;
    }
    audioActive_ = active;
    audioError_ = error;
    emit audioStateChanged();
}

} // namespace Veyra

#include "PlaybackEngine.moc"
