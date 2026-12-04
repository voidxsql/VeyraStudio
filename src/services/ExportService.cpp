#include "ExportService.h"

#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"
#include "render/RenderPlan.h"
#include "render/TimelineRenderer.h"
#include "services/AudioMixer.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/rational.h>
#include <libswscale/swscale.h>
}

namespace Veyra {
namespace {

struct FormatCloser {
    void operator()(AVFormatContext *context) const
    {
        if (context) {
            avformat_free_context(context);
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

struct SwsCloser {
    void operator()(SwsContext *context) const
    {
        if (context) {
            sws_freeContext(context);
        }
    }
};
using SwsPtr = std::unique_ptr<SwsContext, SwsCloser>;

QString containerFor(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("mov")) {
        return QStringLiteral("mov");
    }
    if (suffix == QLatin1String("mkv")) {
        return QStringLiteral("matroska");
    }
    if (suffix == QLatin1String("webm")) {
        return QStringLiteral("webm");
    }
    return QStringLiteral("mp4");
}

AVRational frameRateFor(double fps)
{
    // NTSC rates are exact rationals; writing 29.97 as 2997/100 would drift
    // by about one frame every ten minutes.
    if (std::abs(fps - 23.976) < 0.01) {
        return AVRational{24000, 1001};
    }
    if (std::abs(fps - 29.97) < 0.01) {
        return AVRational{30000, 1001};
    }
    if (std::abs(fps - 59.94) < 0.01) {
        return AVRational{60000, 1001};
    }
    const int numerator = static_cast<int>(std::lround(fps * 1000.0));
    return numerator > 0 ? AVRational{numerator, 1000} : AVRational{30, 1};
}

qint64 estimatedBitrate(const QString &encoderName, int width, int height, double fps)
{
    // Encoders with a quality mode choose their own bitrate from the CRF or
    // quality target; forcing a bitrate on them either does nothing or drops
    // frames to hit it.
    if (encoderName.contains(QLatin1String("x264"))
        || encoderName.contains(QLatin1String("vpx"))
        || encoderName.contains(QLatin1String("openh264"))) {
        return 0;
    }
    const double pixelsPerSecond =
        static_cast<double>(width) * height * std::max(1.0, fps);
    return static_cast<qint64>(std::max(800'000.0, pixelsPerSecond * 0.075));
}

bool openVideoEncoder(const QString &container, int width, int height, double fps, int crf,
                      int bitrateKbps, const QString &preset, AVCodecContext **out,
                      QString *error)
{
    QStringList candidates;
    if (container == QLatin1String("webm")) {
        candidates = {QStringLiteral("libvpx-vp9"), QStringLiteral("libvpx")};
    } else {
        candidates = {QStringLiteral("libx264"), QStringLiteral("libopenh264"),
                      QStringLiteral("h264"), QStringLiteral("mpeg4")};
        if (container == QLatin1String("matroska")) {
            candidates.append(QStringLiteral("libvpx-vp9"));
        }
    }

    const AVRational rate = frameRateFor(fps);
    QStringList failures;
    for (const QString &name : candidates) {
        const AVCodec *codec = avcodec_find_encoder_by_name(name.toLatin1().constData());
        if (!codec) {
            failures.append(QStringLiteral("%1 unavailable").arg(name));
            continue;
        }
        CodecPtr context(avcodec_alloc_context3(codec));
        if (!context) {
            continue;
        }
        context->width = width;
        context->height = height;
        context->pix_fmt = AV_PIX_FMT_YUV420P;
        context->time_base = av_inv_q(rate);
        context->framerate = rate;
        context->gop_size = std::max(1, static_cast<int>(std::lround(fps * 2.0)));
        context->max_b_frames = 2;
        context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        context->thread_count = 0;
        const qint64 bitrate = bitrateKbps > 0 ? static_cast<qint64>(bitrateKbps) * 1000
                                               : estimatedBitrate(name, width, height, fps);
        if (bitrate > 0) {
            context->bit_rate = bitrate;
        }

        if (name.contains(QLatin1String("x264"))) {
            av_opt_set(context->priv_data, "preset", preset.toLatin1().constData(), 0);
            if (bitrateKbps > 0) {
                av_opt_set_int(context->priv_data, "bitrate", bitrateKbps, 0);
            } else {
                av_opt_set_int(context->priv_data, "crf", crf, 0);
            }
        } else if (name.contains(QLatin1String("openh264"))) {
            av_opt_set(context->priv_data, "profile", "high", 0);
            av_opt_set(context->priv_data, "rc_mode", "quality", 0);
        } else if (name.contains(QLatin1String("vpx"))) {
            av_opt_set_int(context->priv_data, "crf", crf, 0);
            av_opt_set(context->priv_data, "b", "0", 0);
            av_opt_set(context->priv_data, "deadline", "good", 0);
        }

        if (avcodec_open2(context.get(), codec, nullptr) >= 0) {
            *out = context.release();
            return true;
        }
        failures.append(QStringLiteral("%1 refused its configuration").arg(name));
    }
    if (error) {
        *error = QStringLiteral("No usable video encoder was found (%1).")
                     .arg(failures.join(QStringLiteral("; ")));
    }
    return false;
}

bool openAudioEncoder(int sampleRate, int bitrateKbps, AVCodecContext **out, QString *error)
{
    const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!codec) {
        codec = avcodec_find_encoder_by_name("libfdk_aac");
    }
    if (!codec) {
        if (error) {
            *error = QStringLiteral("No AAC audio encoder is available.");
        }
        return false;
    }
    CodecPtr context(avcodec_alloc_context3(codec));
    if (!context) {
        if (error) {
            *error = QStringLiteral("The audio encoder could not be allocated.");
        }
        return false;
    }
    context->sample_rate = sampleRate;
    context->sample_fmt = AV_SAMPLE_FMT_FLTP;
    context->bit_rate = std::max(32, bitrateKbps) * 1000;
    context->time_base = AVRational{1, sampleRate};
    context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    av_channel_layout_default(&context->ch_layout, 2);
    if (avcodec_open2(context.get(), codec, nullptr) < 0) {
        if (error) {
            *error = QStringLiteral("The AAC encoder refused its configuration.");
        }
        return false;
    }
    *out = context.release();
    return true;
}

} // namespace

class ExportJob : public QThread
{
    Q_OBJECT

public:
    struct Settings {
        QString outputPath;
        int width = 0;
        int height = 0;
        double fps = 30.0;
        int crf = 20;
        int videoBitrateKbps = 0;
        int audioBitrateKbps = 192;
        bool includeAudio = true;
        qint64 startFrame = 0;
        qint64 endFrame = 0;
        QString preset = QStringLiteral("medium");
    };

    ExportJob(RenderPlan plan, Settings settings, std::atomic_bool *cancelled,
              QObject *parent = nullptr)
        : QThread(parent)
        , plan_(std::move(plan))
        , settings_(std::move(settings))
        , cancelled_(cancelled)
    {
    }

signals:
    void progress(qint64 done, qint64 total, double fps);
    void completed(bool ok, const QString &error, const QString &outputPath);

protected:
    void run() override
    {
        const QString tempPath = settings_.outputPath + QStringLiteral(".veyra-part");
        QString error;
        const bool ok = encode(tempPath, &error);
        if (ok) {
            QFile::remove(settings_.outputPath);
            if (!QFile::rename(tempPath, settings_.outputPath)) {
                QFile::remove(tempPath);
                emit completed(false, QStringLiteral("The finished file could not be moved into "
                                                     "place."),
                               settings_.outputPath);
                return;
            }
        } else {
            QFile::remove(tempPath);
        }
        emit completed(ok, error, settings_.outputPath);
    }

private:
    bool cancelled() const { return cancelled_ && cancelled_->load(); }

    void report(qint64 done, qint64 total, const QElapsedTimer &timer)
    {
        const double seconds = std::max(0.001, timer.elapsed() / 1000.0);
        emit progress(done, total, done / seconds);
    }

    bool encode(const QString &tempPath, QString *error)
    {
        const QString container = containerFor(settings_.outputPath);
        const bool webm = container == QLatin1String("webm");

        AVCodecContext *videoRaw = nullptr;
        if (!openVideoEncoder(container, settings_.width, settings_.height, settings_.fps,
                              settings_.crf, settings_.videoBitrateKbps, settings_.preset,
                              &videoRaw, error)) {
            return false;
        }
        CodecPtr video(videoRaw);
        AVCodecContext *audioRaw = nullptr;
        const bool wantAudio = settings_.includeAudio && !plan_.audio.isEmpty();
        if (wantAudio && !openAudioEncoder(48'000, settings_.audioBitrateKbps, &audioRaw, error)) {
            return false;
        }
        CodecPtr audio(audioRaw);
        if (webm && audio) {
            audio.reset();
            if (error) {
                *error = QStringLiteral("WebM export currently requires an Opus encoder, which "
                                        "this build does not provide. Choose MP4 or MKV.");
            }
            return false;
        }

        AVFormatContext *formatRaw = nullptr;
        if (avformat_alloc_output_context2(&formatRaw, nullptr, container.toLatin1().constData(),
                                           QFile::encodeName(tempPath).constData())
                < 0
            || !formatRaw) {
            if (error) {
                *error = QStringLiteral("The output container could not be created.");
            }
            return false;
        }
        FormatPtr format(formatRaw);

        AVStream *videoStream = avformat_new_stream(format.get(), nullptr);
        AVStream *audioStream = audio ? avformat_new_stream(format.get(), nullptr) : nullptr;
        if (!videoStream || (audio && !audioStream)) {
            if (error) {
                *error = QStringLiteral("The output streams could not be created.");
            }
            return false;
        }
        if (avcodec_parameters_from_context(videoStream->codecpar, video.get()) < 0
            || (audio && avcodec_parameters_from_context(audioStream->codecpar, audio.get()) < 0)) {
            if (error) {
                *error = QStringLiteral("The encoder parameters could not be copied.");
            }
            return false;
        }
        videoStream->time_base = video->time_base;
        if (audioStream) {
            audioStream->time_base = audio->time_base;
        }

        if (!(format->oformat->flags & AVFMT_NOFILE)) {
            if (avio_open(&format->pb, QFile::encodeName(tempPath).constData(),
                          AVIO_FLAG_WRITE)
                < 0) {
                if (error) {
                    *error = QStringLiteral("The output file could not be opened for writing.");
                }
                return false;
            }
        }
        if (avformat_write_header(format.get(), nullptr) < 0) {
            if (error) {
                *error = QStringLiteral("The output header could not be written.");
            }
            if (format->pb) {
                avio_closep(&format->pb);
            }
            return false;
        }

        const qint64 projectStart = std::max<qint64>(0, settings_.startFrame);
        const qint64 projectEnd =
            std::max(projectStart + 1, settings_.endFrame > 0 ? settings_.endFrame
                                                              : plan_.durationFrames);
        const double projectFps = plan_.fps > 0.0 ? plan_.fps : 30.0;
        // Audio is mixed on the project timeline, so a range export starts at
        // the sample that corresponds to its first frame, not at zero.
        const qint64 audioOffset = static_cast<qint64>(
            std::llround(projectStart / projectFps * 48'000.0));
        const qint64 total =
            std::max<qint64>(1, std::llround((projectEnd - projectStart) / projectFps
                                             * settings_.fps));

        // Export is strictly sequential, so a small frame cache is enough;
        // this keeps a 4K export from pinning hundreds of megabytes.
        RenderSession session(64);
        AudioMixer mixer;
        if (audio) {
            mixer.configure(plan_.audio, projectFps, 48'000);
        }

        FramePtr videoFrame(av_frame_alloc());
        FramePtr audioFrame(audio ? av_frame_alloc() : nullptr);
        PacketPtr packet(av_packet_alloc());
        if (!videoFrame || (audio && !audioFrame) || !packet) {
            if (error) {
                *error = QStringLiteral("The export buffers could not be allocated.");
            }
            return false;
        }
        videoFrame->format = AV_PIX_FMT_YUV420P;
        videoFrame->width = settings_.width;
        videoFrame->height = settings_.height;
        if (av_frame_get_buffer(videoFrame.get(), 0) < 0) {
            if (error) {
                *error = QStringLiteral("The video frame buffer could not be allocated.");
            }
            return false;
        }
        if (audioFrame) {
            audioFrame->format = AV_SAMPLE_FMT_FLTP;
            audioFrame->sample_rate = 48'000;
            av_channel_layout_default(&audioFrame->ch_layout, 2);
            audioFrame->nb_samples = std::max(
                1, audio->frame_size > 0
                       ? audio->frame_size
                       : static_cast<int>(std::ceil(48'000.0
                                                    / std::max(1.0, settings_.fps)))
                             + 1);
            if (av_frame_get_buffer(audioFrame.get(), 0) < 0) {
                if (error) {
                    *error = QStringLiteral("The audio frame buffer could not be allocated.");
                }
                return false;
            }
        }

        SwsPtr sws(sws_getContext(settings_.width, settings_.height, AV_PIX_FMT_BGRA,
                                  settings_.width, settings_.height, AV_PIX_FMT_YUV420P,
                                  SWS_BILINEAR, nullptr, nullptr, nullptr));
        if (!sws) {
            if (error) {
                *error = QStringLiteral("The pixel converter could not be created.");
            }
            return false;
        }

        QElapsedTimer timer;
        timer.start();
        QVector<float> audioSamples;
        qint64 audioWritten = audioOffset;
        bool failed = false;

        auto writeVideo = [&](qint64 pts) {
            videoFrame->pts = pts;
            if (avcodec_send_frame(video.get(), videoFrame.get()) < 0) {
                failed = true;
                return;
            }
            while (true) {
                const int result = avcodec_receive_packet(video.get(), packet.get());
                if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                    break;
                }
                if (result < 0) {
                    failed = true;
                    break;
                }
                av_packet_rescale_ts(packet.get(), video->time_base, videoStream->time_base);
                packet->stream_index = videoStream->index;
                if (av_interleaved_write_frame(format.get(), packet.get()) < 0) {
                    failed = true;
                    break;
                }
                av_packet_unref(packet.get());
            }
        };

        QVector<float> audioPending;
        qint64 audioPendingStart = 0;
        const int audioFrameSize = audio && audio->frame_size > 0 ? audio->frame_size : 1024;

        auto encodeAudioFrame = [&](const float *data, int frames, qint64 pts) {
            if (!audio || frames <= 0) {
                return;
            }
            if (av_frame_make_writable(audioFrame.get()) < 0) {
                failed = true;
                return;
            }
            audioFrame->nb_samples = frames;
            audioFrame->pts = pts;
            for (int i = 0; i < frames; ++i) {
                reinterpret_cast<float *>(audioFrame->data[0])[i] = data[i * 2];
                reinterpret_cast<float *>(audioFrame->data[1])[i] = data[i * 2 + 1];
            }
            if (avcodec_send_frame(audio.get(), audioFrame.get()) < 0) {
                failed = true;
                return;
            }
            while (true) {
                const int result = avcodec_receive_packet(audio.get(), packet.get());
                if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                    break;
                }
                if (result < 0) {
                    failed = true;
                    break;
                }
                av_packet_rescale_ts(packet.get(), audio->time_base, audioStream->time_base);
                packet->stream_index = audioStream->index;
                if (av_interleaved_write_frame(format.get(), packet.get()) < 0) {
                    failed = true;
                    break;
                }
                av_packet_unref(packet.get());
            }
        };

        auto drainAudio = [&](bool final) {
            if (!audio) {
                return;
            }
            while (audioPending.size() >= static_cast<qsizetype>(audioFrameSize) * 2
                   && !failed) {
                encodeAudioFrame(audioPending.constData(), audioFrameSize, audioPendingStart);
                audioPending.remove(0, audioFrameSize * 2);
                audioPendingStart += audioFrameSize;
            }
            if (final && !audioPending.isEmpty() && !failed) {
                // Pad the tail so every frame the encoder sees is exactly its
                // frame size; the padding is a few milliseconds of silence.
                const int frames = static_cast<int>(audioPending.size() / 2);
                audioPending.resize(static_cast<qsizetype>(audioFrameSize) * 2);
                for (int i = frames * 2; i < audioFrameSize * 2; ++i) {
                    audioPending[i] = 0.0f;
                }
                encodeAudioFrame(audioPending.constData(), audioFrameSize, audioPendingStart);
                audioPendingStart += audioFrameSize;
                audioPending.clear();
            }
        };

        auto writeAudio = [&](qint64 startSample, int count) {
            if (!audio || count <= 0 || failed) {
                return;
            }
            QVector<float> samples(static_cast<qsizetype>(count) * 2);
            mixer.mix(startSample, count, samples.data());
            audioPending.append(samples);
            drainAudio(false);
        };

        for (qint64 index = 0; index < total; ++index) {
            if (cancelled()) {
                if (format->pb) {
                    avio_closep(&format->pb);
                }
                if (error) {
                    *error = QStringLiteral("Export cancelled.");
                }
                return false;
            }
            const qint64 timelineFrame = std::clamp<qint64>(
                projectStart + static_cast<qint64>(std::floor(index * projectFps
                                                              / std::max(1.0, settings_.fps))),
                projectStart, projectEnd - 1);
            QImage image = session.render(plan_, timelineFrame,
                                          QSize(settings_.width, settings_.height));
            if (image.isNull()) {
                image = QImage(QSize(settings_.width, settings_.height), QImage::Format_ARGB32);
                image.fill(Qt::black);
            } else if (image.format() != QImage::Format_ARGB32) {
                image = image.convertToFormat(QImage::Format_ARGB32);
            }
            if (av_frame_make_writable(videoFrame.get()) < 0) {
                failed = true;
                break;
            }
            const uint8_t *sourceData[4] = {image.constBits(), nullptr, nullptr, nullptr};
            const int sourceStride[4] = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
            sws_scale(sws.get(), sourceData, sourceStride, 0, settings_.height,
                      videoFrame->data, videoFrame->linesize);
            writeVideo(index);

            if (audio) {
                const qint64 targetSample = audioOffset
                    + static_cast<qint64>(std::llround((index + 1) * 48'000.0
                                                       / std::max(1.0, settings_.fps)));
                const int count = static_cast<int>(targetSample - audioWritten);
                writeAudio(audioWritten, count);
                audioWritten = targetSample;
            }

            if (failed) {
                break;
            }
            if (index == total - 1 || index % 4 == 0) {
                report(index + 1, total, timer);
            }
        }

        if (!failed) {
            avcodec_send_frame(video.get(), nullptr);
            while (true) {
                const int result = avcodec_receive_packet(video.get(), packet.get());
                if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                    break;
                }
                if (result < 0) {
                    failed = true;
                    break;
                }
                av_packet_rescale_ts(packet.get(), video->time_base, videoStream->time_base);
                packet->stream_index = videoStream->index;
                if (av_interleaved_write_frame(format.get(), packet.get()) < 0) {
                    failed = true;
                    break;
                }
                av_packet_unref(packet.get());
            }
        }
        if (!failed && audio) {
            drainAudio(true);
            avcodec_send_frame(audio.get(), nullptr);
            while (true) {
                const int result = avcodec_receive_packet(audio.get(), packet.get());
                if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                    break;
                }
                if (result < 0) {
                    failed = true;
                    break;
                }
                av_packet_rescale_ts(packet.get(), audio->time_base, audioStream->time_base);
                packet->stream_index = audioStream->index;
                if (av_interleaved_write_frame(format.get(), packet.get()) < 0) {
                    failed = true;
                    break;
                }
                av_packet_unref(packet.get());
            }
        }

        if (!failed) {
            av_write_trailer(format.get());
        }
        if (format->pb) {
            avio_closep(&format->pb);
        }
        if (failed) {
            if (error) {
                *error = QStringLiteral("The encoder rejected a frame while writing the file.");
            }
            return false;
        }
        return true;
    }

    RenderPlan plan_;
    Settings settings_;
    std::atomic_bool *cancelled_ = nullptr;
};

ExportService::ExportService(QObject *parent)
    : QObject(parent)
{
    status_ = QStringLiteral("Ready");
}

ExportService::~ExportService()
{
    if (job_) {
        cancelled_.store(true);
        job_->wait();
        delete job_;
        job_ = nullptr;
    }
}

void ExportService::setSource(Timeline *timeline, MediaBinModel *mediaBin)
{
    timeline_ = timeline;
    mediaBin_ = mediaBin;
}

QVariantMap ExportService::defaults() const
{
    QVariantMap map;
    if (timeline_) {
        map.insert(QStringLiteral("fps"), timeline_->fps());
        map.insert(QStringLiteral("startFrame"), 0);
        map.insert(QStringLiteral("endFrame"), timeline_->durationFrames());
    }
    map.insert(QStringLiteral("quality"), QStringLiteral("standard"));
    map.insert(QStringLiteral("includeAudio"), true);
    return map;
}

QVariantList ExportService::platformPresets() const
{
    const auto preset = [](const QString &id, const QString &label, const QString &hint,
                           int width, int height, double fps, const QString &quality) {
        return QVariantMap{{QStringLiteral("id"), id},
                           {QStringLiteral("label"), label},
                           {QStringLiteral("hint"), hint},
                           {QStringLiteral("width"), width},
                           {QStringLiteral("height"), height},
                           {QStringLiteral("fps"), fps},
                           {QStringLiteral("quality"), quality}};
    };
    return {
        preset(QStringLiteral("youtube"), QStringLiteral("YouTube 1080p"),
               QStringLiteral("16:9 · 1920 × 1080"), 1920, 1080, 0.0,
               QStringLiteral("high")),
        preset(QStringLiteral("youtube4k"), QStringLiteral("YouTube 4K"),
               QStringLiteral("16:9 · 3840 × 2160"), 3840, 2160, 0.0,
               QStringLiteral("master")),
        preset(QStringLiteral("shorts"), QStringLiteral("YouTube Shorts"),
               QStringLiteral("9:16 · 1080 × 1920"), 1080, 1920, 0.0,
               QStringLiteral("high")),
        preset(QStringLiteral("tiktok"), QStringLiteral("TikTok"),
               QStringLiteral("9:16 · 1080 × 1920 · 30 fps"), 1080, 1920, 30.0,
               QStringLiteral("high")),
        preset(QStringLiteral("reels"), QStringLiteral("Instagram Reels"),
               QStringLiteral("9:16 · 1080 × 1920 · 30 fps"), 1080, 1920, 30.0,
               QStringLiteral("high")),
        preset(QStringLiteral("instagram"), QStringLiteral("Instagram Feed"),
               QStringLiteral("1:1 · 1080 × 1080 · 30 fps"), 1080, 1080, 30.0,
               QStringLiteral("high")),
        preset(QStringLiteral("story"), QStringLiteral("Instagram Story"),
               QStringLiteral("9:16 · 1080 × 1920 · 30 fps"), 1080, 1920, 30.0,
               QStringLiteral("high")),
        preset(QStringLiteral("whatsapp"), QStringLiteral("WhatsApp Status"),
               QStringLiteral("9:16 · 720 × 1280 · 30 fps"), 720, 1280, 30.0,
               QStringLiteral("standard")),
    };
}

QVariantMap ExportService::start(const QVariantMap &options)
{
    auto fail = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), message}};
    };
    if (exporting_) {
        return fail(QStringLiteral("An export is already running."));
    }
    if (!timeline_ || !mediaBin_) {
        return fail(QStringLiteral("There is no project to export."));
    }
    const QString output = options.value(QStringLiteral("outputPath")).toString().trimmed();
    if (output.isEmpty()) {
        return fail(QStringLiteral("Choose where the file should be written."));
    }
    const int width = options.value(QStringLiteral("width"), 0).toInt();
    const int height = options.value(QStringLiteral("height"), 0).toInt();
    const double fps = options.value(QStringLiteral("fps"), 0.0).toDouble();
    if (width < 16 || height < 16 || width > 7680 || height > 7680 || width % 2 != 0
        || height % 2 != 0) {
        return fail(QStringLiteral("The export resolution must be even and between 16 and 7680 "
                                   "pixels."));
    }
    if (fps < 1.0 || fps > 240.0) {
        return fail(QStringLiteral("The export frame rate must be between 1 and 240 fps."));
    }

    const qint64 startFrame = std::max<qint64>(
        0, options.value(QStringLiteral("startFrame"), 0).toLongLong());
    qint64 endFrame = options.value(QStringLiteral("endFrame"), 0).toLongLong();
    if (endFrame <= startFrame) {
        endFrame = timeline_->durationFrames();
    }
    if (endFrame <= startFrame) {
        return fail(QStringLiteral("The timeline is empty; there is nothing to export."));
    }

    RenderPlan plan = RenderPlanner::build(*timeline_, *mediaBin_, QSize(width, height));
    if (plan.layers.isEmpty() && plan.audio.isEmpty()) {
        return fail(QStringLiteral("The timeline has no enabled clips to export."));
    }

    QString quality = options.value(QStringLiteral("quality")).toString();
    int crf = options.value(QStringLiteral("crf"), -1).toInt();
    if (crf < 0) {
        if (quality == QLatin1String("draft")) {
            crf = 28;
        } else if (quality == QLatin1String("high")) {
            crf = 18;
        } else if (quality == QLatin1String("master")) {
            crf = 14;
        } else {
            crf = 21;
        }
    }

    ExportJob::Settings settings;
    settings.outputPath = QFileInfo(output).absoluteFilePath();
    settings.width = width;
    settings.height = height;
    settings.fps = fps;
    settings.crf = std::clamp(crf, 0, 51);
    settings.videoBitrateKbps =
        options.value(QStringLiteral("videoBitrateKbps"), 0).toInt();
    settings.audioBitrateKbps =
        options.value(QStringLiteral("audioBitrateKbps"), 192).toInt();
    settings.includeAudio = options.value(QStringLiteral("includeAudio"), true).toBool();
    settings.startFrame = startFrame;
    settings.endFrame = std::min(endFrame, plan.durationFrames > 0 ? plan.durationFrames
                                                                   : endFrame);
    settings.preset = options.value(QStringLiteral("preset"), QStringLiteral("medium")).toString();

    if (QFileInfo(settings.outputPath).absolutePath().isEmpty()
        || !QDir(QFileInfo(settings.outputPath).absolutePath()).exists()) {
        return fail(QStringLiteral("The output folder does not exist."));
    }

    cancelled_.store(false);
    outputPath_ = settings.outputPath;
    error_.clear();
    renderedFrames_ = 0;
    totalFrames_ = 0;
    encodingFps_ = 0.0;
    estimatedRemainingMs_ = -1;
    progress_ = 0.0;
    emit outputPathChanged();
    emit errorChanged();
    emit progressChanged();
    setStatus(QStringLiteral("Preparing export…"));
    setExporting(true);

    job_ = new ExportJob(std::move(plan), settings, &cancelled_, this);
    connect(job_, &ExportJob::progress, this, &ExportService::onJobProgress,
            Qt::QueuedConnection);
    connect(job_, &ExportJob::completed, this, &ExportService::onJobFinished,
            Qt::QueuedConnection);
    job_->start();
    return QVariantMap{{QStringLiteral("ok"), true}};
}

void ExportService::cancel()
{
    if (!exporting_ || !job_) {
        return;
    }
    cancelled_.store(true);
    setStatus(QStringLiteral("Cancelling…"));
}

void ExportService::onJobProgress(qint64 done, qint64 total, double fps)
{
    renderedFrames_ = done;
    totalFrames_ = total;
    encodingFps_ = fps;
    progress_ = total > 0 ? static_cast<double>(done) / total : 0.0;
    const qint64 remaining = fps > 0.0
                                 ? static_cast<qint64>(std::llround((total - done) / fps * 1000.0))
                                 : -1;
    estimatedRemainingMs_ = remaining;
    setStatus(QStringLiteral("Rendering %1 / %2 frames").arg(done).arg(total));
    emit progressChanged();
}

void ExportService::onJobFinished(bool ok, const QString &error, const QString &outputPath)
{
    if (job_) {
        job_->wait();
        job_->deleteLater();
        job_ = nullptr;
    }
    if (!ok) {
        error_ = error;
        emit errorChanged();
    }
    setExporting(false);
    progress_ = ok ? 1.0 : progress_;
    setStatus(ok ? QStringLiteral("Export finished") : error);
    emit progressChanged();
    emit finished(ok, error, outputPath);
}

void ExportService::setExporting(bool exporting)
{
    if (exporting_ == exporting) {
        return;
    }
    exporting_ = exporting;
    emit exportingChanged();
}

void ExportService::setStatus(const QString &status)
{
    if (status_ == status) {
        return;
    }
    status_ = status;
    emit statusChanged();
}

} // namespace Veyra

#include "ExportService.moc"
