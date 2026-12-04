#include "AudioMixer.h"

#include "infrastructure/ffmpeg/FFmpegProbe.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>

#include <algorithm>
#include <cmath>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace Veyra {
namespace {

struct FormatCloser {
    void operator()(AVFormatContext *context) const
    {
        if (context) {
            avformat_close_input(&context);
        }
    }
};
using FormatPtr = std::unique_ptr<AVFormatContext, FormatCloser>;

struct CodecCloser {
    void operator()(AVCodecContext *context) const
    {
        if (context) {
            avcodec_free_context(&context);
        }
    }
};
using CodecPtr = std::unique_ptr<AVCodecContext, CodecCloser>;

struct FrameDeleter {
    void operator()(AVFrame *frame) const { av_frame_free(&frame); }
};
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;

struct PacketDeleter {
    void operator()(AVPacket *packet) const { av_packet_free(&packet); }
};
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;

struct SwrCloser {
    void operator()(SwrContext *context) const
    {
        if (context) {
            swr_free(&context);
        }
    }
};
using SwrPtr = std::unique_ptr<SwrContext, SwrCloser>;

bool openInput(const QString &path, AVFormatContext **context)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || !info.isReadable()) {
        return false;
    }
    AVFormatContext *raw = nullptr;
    if (avformat_open_input(&raw, QFile::encodeName(info.absoluteFilePath()).constData(), nullptr,
                            nullptr)
        < 0) {
        return false;
    }
    if (avformat_find_stream_info(raw, nullptr) < 0) {
        avformat_close_input(&raw);
        return false;
    }
    *context = raw;
    return true;
}

/// Streams one source at the output rate, stereo float. Seeking is tolerant:
/// readAt() keeps a small decoded buffer and seeks only on discontinuities.
class AudioReader
{
public:
    ~AudioReader() { close(); }

    bool open(const QString &path, int outputRate)
    {
        close();
        outputRate_ = outputRate;
        if (!openInput(path, &format_)) {
            return false;
        }
        streamIndex_ =
            av_find_best_stream(format_, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (streamIndex_ < 0) {
            return false;
        }
        const AVStream *stream = format_->streams[streamIndex_];
        const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!codec) {
            return false;
        }
        decoder_.reset(avcodec_alloc_context3(codec));
        if (!decoder_ || avcodec_parameters_to_context(decoder_.get(), stream->codecpar) < 0
            || avcodec_open2(decoder_.get(), codec, nullptr) < 0) {
            return false;
        }
        packet_.reset(av_packet_alloc());
        frame_.reset(av_frame_alloc());

        AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
        SwrContext *rawSwr = nullptr;
        if (swr_alloc_set_opts2(&rawSwr, &outLayout, AV_SAMPLE_FMT_FLT, outputRate,
                                &decoder_->ch_layout, decoder_->sample_fmt,
                                decoder_->sample_rate, 0, nullptr)
            < 0
            || !rawSwr || swr_init(rawSwr) < 0) {
            if (rawSwr) {
                swr_free(&rawSwr);
            }
            return false;
        }
        swr_.reset(rawSwr);
        timeBase_ = stream->time_base;
        return packet_ && frame_;
    }

    void close()
    {
        buffer_.clear();
        bufferStartUs_ = -1;
        eof_ = false;
        swr_.reset();
        decoder_.reset();
        packet_.reset();
        frame_.reset();
        if (format_) {
            avformat_close_input(&format_);
        }
        format_ = nullptr;
        streamIndex_ = -1;
    }

    /// Fills `out` with `count` interleaved stereo samples starting at
    /// `sourceUs`. Missing tails are zero-filled. Returns real samples produced.
    int readAt(qint64 sourceUs, int count, float *out)
    {
        if (!format_ || count <= 0) {
            std::fill(out, out + count * 2, 0.0f);
            return 0;
        }
        const qint64 bufferedUs =
            bufferStartUs_ < 0 ? 0 : static_cast<qint64>(
                static_cast<double>(buffer_.size() / 2) / outputRate_ * 1'000'000.0);
        const qint64 tolerance = 35'000;
        if (bufferStartUs_ < 0 || sourceUs < bufferStartUs_ - 5'000
            || sourceUs > bufferStartUs_ + bufferedUs + tolerance) {
            seekTo(sourceUs);
        }

        // After a seek the real buffer origin is unknown until the first frame
        // is decoded. The decoder usually lands a little before the requested
        // position, so the offset below discards those leading samples.
        int offsetSamples = 0;
        while (!eof_) {
            if (bufferStartUs_ >= 0) {
                offsetSamples = std::max(
                    0, static_cast<int>(std::llround(
                           (sourceUs - bufferStartUs_) / 1'000'000.0 * outputRate_)));
            }
            if (bufferStartUs_ >= 0
                && static_cast<int>(buffer_.size() / 2) >= offsetSamples + count) {
                break;
            }
            if (!decodeMore()) {
                break;
            }
        }
        if (bufferStartUs_ < 0) {
            std::fill(out, out + count * 2, 0.0f);
            return 0;
        }

        const int available = std::max(0, static_cast<int>(buffer_.size() / 2) - offsetSamples);
        const int produced = std::min(count, available);
        if (produced > 0) {
            std::copy(buffer_.constBegin() + offsetSamples * 2,
                      buffer_.constBegin() + (offsetSamples + produced) * 2, out);
        }
        std::fill(out + produced * 2, out + count * 2, 0.0f);

        const int consumed =
            std::min(static_cast<int>(buffer_.size() / 2), offsetSamples + produced);
        if (consumed > 0) {
            buffer_.remove(0, consumed * 2);
            bufferStartUs_ += static_cast<qint64>(static_cast<double>(consumed) / outputRate_
                                                  * 1'000'000.0);
        }
        return produced;
    }

private:
    void seekTo(qint64 sourceUs)
    {
        if (!format_ || streamIndex_ < 0) {
            return;
        }
        const int64_t target = static_cast<int64_t>(std::max<qint64>(0, sourceUs));
        av_seek_frame(format_, streamIndex_,
                      av_rescale_q(target, AV_TIME_BASE_Q,
                                   format_->streams[streamIndex_]->time_base),
                      AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(decoder_.get());
        buffer_.clear();
        // The first decoded frame establishes the real buffer origin. Audio
        // seek usually lands on a packet boundary slightly before the target.
        bufferStartUs_ = -1;
        eof_ = false;
    }

    bool decodeMore()
    {
        if (!format_ || eof_) {
            return false;
        }
        while (true) {
            const int readResult = av_read_frame(format_, packet_.get());
            if (readResult < 0) {
                eof_ = true;
                avcodec_send_packet(decoder_.get(), nullptr);
            } else if (packet_->stream_index != streamIndex_) {
                av_packet_unref(packet_.get());
                continue;
            } else {
                const int sendResult = avcodec_send_packet(decoder_.get(), packet_.get());
                av_packet_unref(packet_.get());
                if (sendResult < 0) {
                    continue;
                }
            }

            const int receiveResult = avcodec_receive_frame(decoder_.get(), frame_.get());
            if (receiveResult == AVERROR(EAGAIN)) {
                if (eof_) {
                    return false;
                }
                continue;
            }
            if (receiveResult < 0) {
                eof_ = true;
                return false;
            }

            const int outCapacity = swr_get_out_samples(swr_.get(), frame_->nb_samples);
            if (outCapacity <= 0) {
                av_frame_unref(frame_.get());
                continue;
            }
            QVector<float> converted(outCapacity * 2);
            uint8_t *outData[1] = {reinterpret_cast<uint8_t *>(converted.data())};
            const int produced =
                swr_convert(swr_.get(), outData, outCapacity,
                            const_cast<const uint8_t **>(frame_->extended_data),
                            frame_->nb_samples);
            qint64 frameUs = bufferStartUs_ < 0 ? 0 : bufferStartUs_;
            if (frame_->best_effort_timestamp != AV_NOPTS_VALUE) {
                frameUs = static_cast<qint64>(frame_->best_effort_timestamp * av_q2d(timeBase_)
                                              * 1'000'000.0);
            }
            av_frame_unref(frame_.get());
            if (produced <= 0) {
                continue;
            }
            converted.resize(produced * 2);
            if (bufferStartUs_ < 0) {
                bufferStartUs_ = frameUs;
            } else {
                const qint64 endUs =
                    bufferStartUs_
                    + static_cast<qint64>(static_cast<double>(buffer_.size() / 2) / outputRate_
                                          * 1'000'000.0);
                if (frameUs > endUs + 2'000) {
                    const int silence = static_cast<int>(
                        static_cast<double>(frameUs - endUs) / 1'000'000.0 * outputRate_);
                    buffer_.insert(buffer_.end(), silence * 2, 0.0f);
                }
            }
            buffer_.append(converted);
            return true;
        }
    }

    AVFormatContext *format_ = nullptr;
    int streamIndex_ = -1;
    CodecPtr decoder_;
    SwrPtr swr_;
    PacketPtr packet_;
    FramePtr frame_;
    AVRational timeBase_{1, 1};
    int outputRate_ = 48'000;
    QVector<float> buffer_;
    qint64 bufferStartUs_ = -1;
    bool eof_ = false;
};

} // namespace

struct AudioMixer::Impl {
    struct ClipState {
        std::shared_ptr<AudioReader> reader;
        SwrContext *speedSwr = nullptr;
        QVector<float> pending;
        double speed = 1.0;
        qint64 timelineNext = -1;
        qint64 sourceCursor = -1;
        bool exhausted = false;

        // Noise-reduction DSP. The high-pass removes rumble, and a smoothed
        // downward expander attenuates the signal while it stays below the
        // noise floor. Both are stateful, so they are reset on every seek.
        float hpZ1[2]{0.0f, 0.0f};
        float hpZ2[2]{0.0f, 0.0f};
        float hpB0 = 1.0f;
        float hpB1 = 0.0f;
        float hpB2 = 0.0f;
        float hpA1 = 0.0f;
        float hpA2 = 0.0f;
        float envAttack = 0.0f;
        float envRelease = 0.0f;
        float gateAttack = 0.0f;
        float gateRelease = 0.0f;
        float denoiseEnv = 0.0f;
        float denoiseGate = 1.0f;
        bool dspReady = false;

        void resetDenoise()
        {
            hpZ1[0] = hpZ1[1] = 0.0f;
            hpZ2[0] = hpZ2[1] = 0.0f;
            denoiseEnv = 0.0f;
            denoiseGate = 1.0f;
        }

        void prepareDenoise(int rate)
        {
            if (dspReady) {
                return;
            }
            constexpr float kPi = 3.14159265358979323846f;
            constexpr float kFrequency = 80.0f;
            constexpr float kQ = 0.70710678f;
            const float w0 = 2.0f * kPi * kFrequency / static_cast<float>(rate);
            const float cosW = std::cos(w0);
            const float alpha = std::sin(w0) / (2.0f * kQ);
            const float a0 = 1.0f + alpha;
            hpB0 = ((1.0f + cosW) * 0.5f) / a0;
            hpB1 = (-(1.0f + cosW)) / a0;
            hpB2 = hpB0;
            hpA1 = (-2.0f * cosW) / a0;
            hpA2 = (1.0f - alpha) / a0;
            envAttack = std::exp(-1.0f / (static_cast<float>(rate) * 0.004f));
            envRelease = std::exp(-1.0f / (static_cast<float>(rate) * 0.150f));
            gateAttack = std::exp(-1.0f / (static_cast<float>(rate) * 0.003f));
            gateRelease = std::exp(-1.0f / (static_cast<float>(rate) * 0.090f));
            dspReady = true;
        }

        void applyDenoise(float &left, float &right, float strength, float threshold)
        {
            const float inL = left;
            const float inR = right;
            left = hpB0 * inL + hpZ1[0];
            hpZ1[0] = hpB1 * inL - hpA1 * left + hpZ2[0];
            hpZ2[0] = hpB2 * inL - hpA2 * left;
            right = hpB0 * inR + hpZ1[1];
            hpZ1[1] = hpB1 * inR - hpA1 * right + hpZ2[1];
            hpZ2[1] = hpB2 * inR - hpA2 * right;

            const float peak = std::max(std::abs(left), std::abs(right));
            const float envCoefficient = peak > denoiseEnv ? envAttack : envRelease;
            denoiseEnv = envCoefficient * denoiseEnv + (1.0f - envCoefficient) * peak;
            const float target = denoiseEnv > threshold ? 1.0f : 0.0f;
            const float gateCoefficient = target > denoiseGate ? gateAttack : gateRelease;
            denoiseGate = gateCoefficient * denoiseGate + (1.0f - gateCoefficient) * target;
            const float applied = 1.0f - strength * (1.0f - denoiseGate);
            left *= applied;
            right *= applied;
        }

        ~ClipState()
        {
            if (speedSwr) {
                swr_free(&speedSwr);
            }
        }

        bool ensureResampler(int outputRate, double clipSpeed)
        {
            if (speedSwr) {
                return true;
            }
            const int inputRate =
                std::max(1, static_cast<int>(std::llround(outputRate * clipSpeed)));
            AVChannelLayout layout = AV_CHANNEL_LAYOUT_STEREO;
            SwrContext *raw = nullptr;
            if (swr_alloc_set_opts2(&raw, &layout, AV_SAMPLE_FMT_FLT, outputRate, &layout,
                                    AV_SAMPLE_FMT_FLT, inputRate, 0, nullptr)
                    < 0
                || !raw) {
                return false;
            }
            if (swr_init(raw) < 0) {
                swr_free(&raw);
                return false;
            }
            speedSwr = raw;
            speed = clipSpeed;
            return true;
        }
    };

    QHash<QString, std::shared_ptr<ClipState>> states;
    QVector<float> clipBuffer;
    QVector<float> converted;
};

AudioMixer::AudioMixer()
    : impl_(std::make_unique<Impl>())
{
}

AudioMixer::~AudioMixer() = default;

void AudioMixer::configure(QVector<AudioMixSource> sources, double fps, int sampleRate)
{
    FFmpegProbe::initialize();
    sources_ = std::move(sources);
    fps_ = fps > 0.0 ? fps : 30.0;
    sampleRate_ = sampleRate > 0 ? sampleRate : 48'000;
    impl_->states.clear();
    impl_->clipBuffer.clear();
    impl_->converted.clear();
}

void AudioMixer::reset()
{
    for (auto &state : impl_->states) {
        state->pending.clear();
        state->timelineNext = -1;
        state->sourceCursor = -1;
        state->exhausted = false;
        state->resetDenoise();
        if (state->speedSwr) {
            swr_free(&state->speedSwr);
        }
    }
}

void AudioMixer::mix(qint64 startSample, int frames, float *out)
{
    if (!out || frames <= 0) {
        return;
    }
    std::fill(out, out + static_cast<qsizetype>(frames) * 2, 0.0f);
    if (sources_.isEmpty() || sampleRate_ <= 0 || fps_ <= 0.0) {
        return;
    }

    const qint64 rate = sampleRate_;
    const qint64 blockEnd = startSample + frames;
    for (const AudioMixSource &source : sources_) {
        if (source.path.isEmpty() || source.speed <= 0.0) {
            continue;
        }
        const qint64 clipStart =
            static_cast<qint64>(std::llround(source.startFrame / fps_ * rate));
        const qint64 clipEnd =
            static_cast<qint64>(std::llround(source.endFrame / fps_ * rate));
        const qint64 audibleStart = std::max(startSample, clipStart);
        const qint64 audibleEnd = std::min(blockEnd, clipEnd);
        if (audibleStart >= audibleEnd) {
            continue;
        }

        auto statePtr = impl_->states.value(source.clipId);
        if (!statePtr) {
            statePtr = std::make_shared<Impl::ClipState>();
            statePtr->reader = std::make_shared<AudioReader>();
            if (!statePtr->reader->open(source.path, sampleRate_)) {
                // Remember the failure: retrying an unreadable file every block
                // would reopen the container twenty times per second.
                statePtr->reader.reset();
                statePtr->exhausted = true;
            }
            impl_->states.insert(source.clipId, statePtr);
        }
        Impl::ClipState &state = *statePtr;
        if (!state.reader) {
            continue;
        }

        const qint64 sourceInSample =
            static_cast<qint64>(std::llround(source.sourceInUs / 1'000'000.0 * rate));
        const qint64 sourceOutSample =
            static_cast<qint64>(std::llround(source.sourceOutUs / 1'000'000.0 * rate));
        const bool unitSpeed = std::abs(source.speed - 1.0) < 1e-6;

        if (state.timelineNext != audibleStart) {
            // Discontinuity: first block, a seek, or a new clip boundary.
            state.pending.clear();
            state.exhausted = false;
            state.timelineNext = audibleStart;
            state.resetDenoise();
            const qint64 offset = audibleStart - clipStart;
            state.sourceCursor =
                sourceInSample + static_cast<qint64>(std::llround(offset * source.speed));
            if (state.speedSwr) {
                swr_free(&state.speedSwr);
            }
        }
        if (state.sourceCursor < 0) {
            state.sourceCursor = sourceInSample;
        }

        const int outOffset = static_cast<int>(audibleStart - startSample);
        const int outCount = static_cast<int>(audibleEnd - audibleStart);
        const float volume = static_cast<float>(source.volume);
        const qint64 fadeInSamples = static_cast<qint64>(
            std::llround(std::clamp(source.fadeInSeconds, 0.0, 10.0) * rate));
        const qint64 fadeOutSamples = static_cast<qint64>(
            std::llround(std::clamp(source.fadeOutSeconds, 0.0, 10.0) * rate));
        const float denoiseStrength =
            static_cast<float>(std::clamp(source.noiseReduction, 0.0, 1.0));
        const float denoiseThreshold =
            std::pow(10.0f, (-55.0f + 18.0f * denoiseStrength) / 20.0f);
        if (denoiseStrength > 0.0f) {
            state.prepareDenoise(sampleRate_);
        }

        const auto mixSample = [&](float left, float right, qint64 timelineSample,
                                   int target) {
            if (denoiseStrength > 0.0f) {
                state.applyDenoise(left, right, denoiseStrength, denoiseThreshold);
            }
            float gain = 1.0f;
            if (fadeInSamples > 0) {
                gain = std::min(gain, static_cast<float>(timelineSample - clipStart)
                                         / static_cast<float>(fadeInSamples));
            }
            if (fadeOutSamples > 0) {
                gain = std::min(gain, static_cast<float>(clipEnd - timelineSample)
                                         / static_cast<float>(fadeOutSamples));
            }
            gain = std::clamp(gain, 0.0f, 1.0f);
            out[target] += left * volume * gain;
            out[target + 1] += right * volume * gain;
        };

        if (!unitSpeed && !state.ensureResampler(sampleRate_, source.speed)) {
            continue;
        }

        int written = 0;
        while (written < outCount && !state.exhausted) {
            const int pendingFrames = static_cast<int>(state.pending.size() / 2);
            if (pendingFrames > 0) {
                const int take = std::min(outCount - written, pendingFrames);
                for (int i = 0; i < take; ++i) {
                    const int target = (outOffset + written + i) * 2;
                    mixSample(state.pending[i * 2], state.pending[i * 2 + 1],
                              audibleStart + written + i, target);
                }
                state.pending.remove(0, take * 2);
                written += take;
                continue;
            }

            const qint64 remaining =
                std::max<qint64>(0, sourceOutSample - state.sourceCursor);
            if (remaining <= 0) {
                state.exhausted = true;
                break;
            }

            const int neededOutput = outCount - written;
            qint64 inputWanted64 =
                unitSpeed
                    ? neededOutput
                    : static_cast<qint64>(std::ceil(neededOutput * source.speed)) + 2;
            inputWanted64 = std::min(inputWanted64, remaining);
            const int inputWanted =
                static_cast<int>(std::max<qint64>(1, std::min<qint64>(inputWanted64, 1'000'000)));

            if (impl_->clipBuffer.size() < static_cast<qsizetype>(inputWanted) * 2) {
                impl_->clipBuffer.resize(static_cast<qsizetype>(inputWanted) * 2);
            }
            const qint64 sourceUs = state.sourceCursor * 1'000'000LL / rate;
            const int produced =
                state.reader->readAt(sourceUs, inputWanted, impl_->clipBuffer.data());
            if (produced <= 0) {
                state.exhausted = true;
                break;
            }
            state.sourceCursor += produced;

            if (unitSpeed) {
                const int take = std::min(neededOutput, produced);
                for (int i = 0; i < take; ++i) {
                    const int target = (outOffset + written + i) * 2;
                    mixSample(impl_->clipBuffer[i * 2], impl_->clipBuffer[i * 2 + 1],
                              audibleStart + written + i, target);
                }
                written += take;
                if (produced < inputWanted) {
                    state.exhausted = true;
                }
                continue;
            }

            const int capacity = swr_get_out_samples(state.speedSwr, produced);
            if (capacity <= 0) {
                state.exhausted = true;
                break;
            }
            if (impl_->converted.size() < static_cast<qsizetype>(capacity) * 2) {
                impl_->converted.resize(static_cast<qsizetype>(capacity) * 2);
            }
            uint8_t *inData[1] = {
                reinterpret_cast<uint8_t *>(impl_->clipBuffer.data())};
            uint8_t *outData[1] = {
                reinterpret_cast<uint8_t *>(impl_->converted.data())};
            const int convertedFrames =
                swr_convert(state.speedSwr, outData, capacity,
                            const_cast<const uint8_t **>(inData), produced);
            if (convertedFrames > 0) {
                const int samples = convertedFrames * 2;
                state.pending.reserve(state.pending.size() + samples);
                for (int i = 0; i < samples; ++i) {
                    state.pending.append(impl_->converted.at(i));
                }
            } else if (produced < inputWanted) {
                state.exhausted = true;
            }
        }
        state.timelineNext = audibleStart + written;
    }
}

} // namespace Veyra
