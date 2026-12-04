#pragma once

#include <QString>
#include <QVector>

#include <memory>

namespace Veyra {

/// One audible clip in the playback plan. Timeline positions are frames at the
/// project frame rate; source ranges are microseconds.
struct AudioMixSource {
    QString clipId;
    QString path;
    qint64 startFrame = 0;
    qint64 endFrame = 0;
    qint64 sourceInUs = 0;
    qint64 sourceOutUs = 0;
    double speed = 1.0;
    double volume = 1.0;
    /// Fade lengths measured from the clip's timeline edges, in seconds.
    double fadeInSeconds = 0.0;
    double fadeOutSeconds = 0.0;
    /// 0 = off, 1 = strongest. Applies a high-pass filter and a downward
    /// expander (noise gate) to the clip before it reaches the mix.
    double noiseReduction = 0.0;
};

/// Sample-accurate timeline audio mixer. It decodes through FFmpeg, converts
/// everything to interleaved stereo float at the output rate, and applies clip
/// speed by resampling the source. Resampling means pitch follows speed, which
/// is the honest behaviour for a retime without a time-stretch engine.
///
/// One instance owns decoder state and must be used from a single thread.
class AudioMixer
{
public:
    AudioMixer();
    ~AudioMixer();
    AudioMixer(const AudioMixer &) = delete;
    AudioMixer &operator=(const AudioMixer &) = delete;

    void configure(QVector<AudioMixSource> sources, double fps, int sampleRate);

    /// Drops buffered resampler/output state but keeps decoders open. Call after
    /// a seek; the next mix() starts from the requested timeline position.
    void reset();

    /// Fills `frames` interleaved stereo float samples starting at timeline
    /// sample `startSample`. Missing or ended audio is zero-filled.
    void mix(qint64 startSample, int frames, float *out);

    [[nodiscard]] bool hasSources() const { return !sources_.isEmpty(); }
    [[nodiscard]] double fps() const { return fps_; }
    [[nodiscard]] int sampleRate() const { return sampleRate_; }

private:
    struct Impl;

    QVector<AudioMixSource> sources_;
    std::unique_ptr<Impl> impl_;
    double fps_ = 30.0;
    int sampleRate_ = 48'000;
};

} // namespace Veyra
