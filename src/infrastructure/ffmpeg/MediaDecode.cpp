#include "MediaDecode.h"

#include "FFmpegProbe.h"

#include <QFile>
#include <QImageReader>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace Veyra {
namespace {

QString ffmpegError(int code)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, buffer, sizeof(buffer));
    return QString::fromUtf8(buffer);
}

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

struct SwsCloser {
    void operator()(SwsContext *context) const
    {
        if (context) {
            sws_freeContext(context);
        }
    }
};
using SwsPtr = std::unique_ptr<SwsContext, SwsCloser>;

bool openInput(const QString &filePath, AVFormatContext **context, QString *error)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile() || !info.isReadable()) {
        if (error) {
            *error = QStringLiteral("The source file is missing or unreadable.");
        }
        return false;
    }
    AVFormatContext *raw = nullptr;
    const int result =
        avformat_open_input(&raw, QFile::encodeName(info.absoluteFilePath()).constData(), nullptr,
                           nullptr);
    if (result < 0) {
        if (error) {
            *error = QStringLiteral("Could not open media: %1").arg(ffmpegError(result));
        }
        return false;
    }
    if (avformat_find_stream_info(raw, nullptr) < 0) {
        avformat_close_input(&raw);
        if (error) {
            *error = QStringLiteral("Could not read media stream information.");
        }
        return false;
    }
    *context = raw;
    return true;
}

QImage frameToImage(const AVFrame *frame, int targetWidth, QString *error)
{
    if (!frame || frame->width <= 0 || frame->height <= 0 || targetWidth <= 0) {
        if (error) {
            *error = QStringLiteral("The decoded frame has invalid dimensions.");
        }
        return {};
    }
    const int width = std::min(targetWidth, frame->width);
    const int height = std::max(1, static_cast<int>(std::llround(
                                       static_cast<double>(frame->height) * width / frame->width)));
    QImage image(width, height, QImage::Format_RGB888);
    if (image.isNull()) {
        if (error) {
            *error = QStringLiteral("Could not allocate the thumbnail image.");
        }
        return {};
    }
    SwsPtr sws(sws_getContext(frame->width, frame->height,
                              static_cast<AVPixelFormat>(frame->format), width, height,
                              AV_PIX_FMT_RGB24, SWS_BILINEAR, nullptr, nullptr, nullptr));
    if (!sws) {
        if (error) {
            *error = QStringLiteral("Could not create the image scaler.");
        }
        return {};
    }
    uint8_t *dest[4] = {image.bits(), nullptr, nullptr, nullptr};
    int destStride[4] = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
    sws_scale(sws.get(), frame->data, frame->linesize, 0, frame->height, dest, destStride);
    return image;
}

float readSample(const AVFrame *frame, int channel, int index, int channels)
{
    const AVSampleFormat format = static_cast<AVSampleFormat>(frame->format);
    const bool planar = av_sample_fmt_is_planar(format) != 0;
    const int bytes = av_get_bytes_per_sample(format);
    const uint8_t *data = nullptr;
    if (planar) {
        data = frame->extended_data[channel];
    } else {
        data = frame->extended_data[0] + static_cast<qptrdiff>(index) * channels * bytes
               + static_cast<qptrdiff>(channel) * bytes;
    }
    if (!data) {
        return 0.0f;
    }
    switch (format) {
    case AV_SAMPLE_FMT_U8:
    case AV_SAMPLE_FMT_U8P:
        return (static_cast<int>(*data) - 128) / 128.0f;
    case AV_SAMPLE_FMT_S16:
    case AV_SAMPLE_FMT_S16P:
        return *reinterpret_cast<const int16_t *>(data) / 32768.0f;
    case AV_SAMPLE_FMT_S32:
    case AV_SAMPLE_FMT_S32P:
        return static_cast<float>(*reinterpret_cast<const int32_t *>(data) / 2147483648.0);
    case AV_SAMPLE_FMT_FLT:
    case AV_SAMPLE_FMT_FLTP:
        return *reinterpret_cast<const float *>(data);
    case AV_SAMPLE_FMT_DBL:
    case AV_SAMPLE_FMT_DBLP:
        return static_cast<float>(*reinterpret_cast<const double *>(data));
    case AV_SAMPLE_FMT_S64:
    case AV_SAMPLE_FMT_S64P:
        return static_cast<float>(*reinterpret_cast<const int64_t *>(data) / 9223372036854775808.0);
    default:
        return 0.0f;
    }
}

} // namespace

QImage MediaDecode::imageThumbnail(const QString &filePath, int maxWidth, QString *error)
{
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        if (error) {
            *error = reader.errorString();
        }
        return {};
    }
    const QSize original = reader.size();
    if (original.width() > maxWidth && maxWidth > 0) {
        const int height = std::max(
            1, static_cast<int>(std::llround(static_cast<double>(original.height()) * maxWidth
                                             / original.width())));
        reader.setScaledSize(QSize(maxWidth, height));
    }
    const QImage image = reader.read();
    if (image.isNull() && error) {
        *error = reader.errorString();
    }
    return image;
}

QImage MediaDecode::videoThumbnail(const QString &filePath, int maxWidth, QString *error)
{
    FFmpegProbe::initialize();
    AVFormatContext *raw = nullptr;
    if (!openInput(filePath, &raw, error)) {
        return {};
    }
    FormatPtr format(raw);
    const int videoIndex =
        av_find_best_stream(format.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (videoIndex < 0) {
        if (error) {
            *error = QStringLiteral("The file has no video stream.");
        }
        return {};
    }
    const AVStream *stream = format->streams[videoIndex];
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        if (error) {
            *error = QStringLiteral("No decoder is available for this video codec.");
        }
        return {};
    }
    CodecPtr decoder(avcodec_alloc_context3(codec));
    if (!decoder || avcodec_parameters_to_context(decoder.get(), stream->codecpar) < 0
        || avcodec_open2(decoder.get(), codec, nullptr) < 0) {
        if (error) {
            *error = QStringLiteral("Could not open the video decoder.");
        }
        return {};
    }

    // Seek a little way in to avoid a black first frame on many encoders.
    if (format->duration != AV_NOPTS_VALUE && format->duration > 0) {
        const qint64 target = std::min<qint64>(
            format->duration / 10, static_cast<qint64>(AV_TIME_BASE) * 2);
        if (target > 0) {
            av_seek_frame(format.get(), -1, target, AVSEEK_FLAG_BACKWARD);
        }
    }

    PacketPtr packet(av_packet_alloc());
    FramePtr frame(av_frame_alloc());
    if (!packet || !frame) {
        if (error) {
            *error = QStringLiteral("Could not allocate decoding buffers.");
        }
        return {};
    }

    QImage result;
    while (true) {
        const int readResult = av_read_frame(format.get(), packet.get());
        if (readResult < 0) {
            break;
        }
        if (packet->stream_index != videoIndex) {
            av_packet_unref(packet.get());
            continue;
        }
        if (avcodec_send_packet(decoder.get(), packet.get()) < 0) {
            av_packet_unref(packet.get());
            continue;
        }
        av_packet_unref(packet.get());

        while (true) {
            const int receiveResult = avcodec_receive_frame(decoder.get(), frame.get());
            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
                break;
            }
            if (receiveResult < 0) {
                break;
            }
            result = frameToImage(frame.get(), maxWidth, error);
            av_frame_unref(frame.get());
            if (!result.isNull()) {
                break;
            }
        }
        if (!result.isNull()) {
            break;
        }
    }

    if (result.isNull() && error && error->isEmpty()) {
        *error = QStringLiteral("No video frame could be decoded.");
    }
    return result;
}

QVector<float> MediaDecode::waveform(const QString &filePath, int buckets, QString *error)
{
    FFmpegProbe::initialize();
    buckets = std::clamp(buckets, 64, 4000);
    QVector<float> peaks(buckets, 0.0f);

    AVFormatContext *raw = nullptr;
    if (!openInput(filePath, &raw, error)) {
        return {};
    }
    FormatPtr format(raw);
    const int audioIndex =
        av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioIndex < 0) {
        if (error) {
            *error = QStringLiteral("The file has no audio stream.");
        }
        return {};
    }
    const AVStream *stream = format->streams[audioIndex];
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        if (error) {
            *error = QStringLiteral("No decoder is available for this audio codec.");
        }
        return {};
    }
    CodecPtr decoder(avcodec_alloc_context3(codec));
    if (!decoder || avcodec_parameters_to_context(decoder.get(), stream->codecpar) < 0
        || avcodec_open2(decoder.get(), codec, nullptr) < 0) {
        if (error) {
            *error = QStringLiteral("Could not open the audio decoder.");
        }
        return {};
    }

    double durationSeconds = 0.0;
    if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0) {
        durationSeconds = stream->duration * av_q2d(stream->time_base);
    } else if (format->duration != AV_NOPTS_VALUE && format->duration > 0) {
        durationSeconds = static_cast<double>(format->duration) / AV_TIME_BASE;
    }

    const int sampleRate = stream->codecpar->sample_rate > 0 ? stream->codecpar->sample_rate : 48000;
    const int channels = std::max(1, stream->codecpar->ch_layout.nb_channels);
    qint64 decodedSamples = 0;
    bool sawSamples = false;

    PacketPtr packet(av_packet_alloc());
    FramePtr frame(av_frame_alloc());
    if (!packet || !frame) {
        if (error) {
            *error = QStringLiteral("Could not allocate audio buffers.");
        }
        return {};
    }

    auto consumeFrame = [&] {
        const int samples = frame->nb_samples;
        if (samples <= 0) {
            return;
        }
        sawSamples = true;
        double frameTime = static_cast<double>(decodedSamples) / sampleRate;
        if (frame->best_effort_timestamp != AV_NOPTS_VALUE) {
            frameTime = frame->best_effort_timestamp * av_q2d(stream->time_base);
        }
        const double usableDuration =
            durationSeconds > 0.001 ? durationSeconds : (frameTime + samples / sampleRate);
        for (int i = 0; i < samples; ++i) {
            float amplitude = 0.0f;
            for (int channel = 0; channel < channels; ++channel) {
                amplitude = std::max(amplitude,
                                     std::abs(readSample(frame.get(), channel, i, channels)));
            }
            const double time = frameTime + static_cast<double>(i) / sampleRate;
            int bucket = static_cast<int>(time / usableDuration * buckets);
            bucket = std::clamp(bucket, 0, buckets - 1);
            peaks[bucket] = std::max(peaks[bucket], std::min(1.0f, amplitude));
        }
        decodedSamples += samples;
    };

    while (av_read_frame(format.get(), packet.get()) >= 0) {
        if (packet->stream_index == audioIndex) {
            if (avcodec_send_packet(decoder.get(), packet.get()) >= 0) {
                while (avcodec_receive_frame(decoder.get(), frame.get()) >= 0) {
                    consumeFrame();
                    av_frame_unref(frame.get());
                }
            }
        }
        av_packet_unref(packet.get());
    }
    avcodec_send_packet(decoder.get(), nullptr);
    while (avcodec_receive_frame(decoder.get(), frame.get()) >= 0) {
        consumeFrame();
        av_frame_unref(frame.get());
    }

    if (!sawSamples) {
        if (error) {
            *error = QStringLiteral("No audio samples could be decoded.");
        }
        return {};
    }
    return peaks;
}

} // namespace Veyra
