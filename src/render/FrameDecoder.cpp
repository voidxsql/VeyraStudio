#include "FrameDecoder.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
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

struct SwsCloser {
    void operator()(SwsContext *context) const
    {
        if (context) {
            sws_freeContext(context);
        }
    }
};
using SwsPtr = std::unique_ptr<SwsContext, SwsCloser>;

int displayRotation(const AVStream *stream)
{
    if (!stream || !stream->codecpar) {
        return 0;
    }
    const AVPacketSideData *sideData = av_packet_side_data_get(
        stream->codecpar->coded_side_data, stream->codecpar->nb_coded_side_data,
        AV_PKT_DATA_DISPLAYMATRIX);
    if (!sideData || sideData->size < 9 * static_cast<int>(sizeof(int32_t))) {
        return 0;
    }
    const double angle =
        av_display_rotation_get(reinterpret_cast<const int32_t *>(sideData->data));
    int rotation = static_cast<int>(std::llround(angle)) % 360;
    if (rotation < 0) {
        rotation += 360;
    }
    // Only right-angle rotations are applied; odd display matrices are rare
    // and rotating by an arbitrary angle would soften every frame.
    if (rotation % 90 != 0) {
        return 0;
    }
    return rotation;
}

QSize fitSize(const QSize &source, const QSize &bounds)
{
    if (source.isEmpty() || bounds.isEmpty()) {
        return {};
    }
    return source.scaled(bounds, Qt::KeepAspectRatio);
}

} // namespace

struct FrameDecoder::Impl {
    QString path;
    FormatPtr format;
    CodecPtr decoder;
    PacketPtr packet;
    FramePtr frame;
    int streamIndex = -1;
    int rotation = 0;
    QSize size;
    double fps = 0.0;
    qint64 frameDurationUs = 33'333;
    qint64 lastDecodedUs = -1;
    qint64 lastImageUs = -1;
    QImage lastImage;
    bool eof = false;
    bool openTried = false;
    bool image = false;
    bool imageLoaded = false;
    QImage still;
    QString error;

    bool open()
    {
        if (openTried) {
            return decoder != nullptr || image;
        }
        openTried = true;

        QImageReader reader(path);
        reader.setAutoTransform(true);
        if (reader.canRead() && reader.size().isValid()) {
            image = true;
            return true;
        }

        AVFormatContext *raw = nullptr;
        const QFileInfo info(path);
        if (!info.exists() || !info.isFile() || !info.isReadable()) {
            error = QStringLiteral("The media file is missing or unreadable.");
            return false;
        }
        if (avformat_open_input(&raw, QFile::encodeName(info.absoluteFilePath()).constData(),
                                nullptr, nullptr)
            < 0) {
            error = QStringLiteral("FFmpeg could not open the media file.");
            return false;
        }
        format.reset(raw);
        if (avformat_find_stream_info(format.get(), nullptr) < 0) {
            error = QStringLiteral("FFmpeg could not read stream information.");
            format.reset();
            return false;
        }
        streamIndex =
            av_find_best_stream(format.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (streamIndex < 0) {
            error = QStringLiteral("The media file has no video stream.");
            return false;
        }
        const AVStream *stream = format->streams[streamIndex];
        const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!codec) {
            error = QStringLiteral("No decoder is available for this video codec.");
            return false;
        }
        decoder.reset(avcodec_alloc_context3(codec));
        if (!decoder || avcodec_parameters_to_context(decoder.get(), stream->codecpar) < 0
            || avcodec_open2(decoder.get(), codec, nullptr) < 0) {
            error = QStringLiteral("The video decoder could not be opened.");
            decoder.reset();
            return false;
        }
        packet.reset(av_packet_alloc());
        frame.reset(av_frame_alloc());
        if (!packet || !frame) {
            error = QStringLiteral("FFmpeg could not allocate decode buffers.");
            return false;
        }
        size = QSize(stream->codecpar->width, stream->codecpar->height);
        rotation = displayRotation(stream);
        const AVRational rate = stream->avg_frame_rate.num > 0 ? stream->avg_frame_rate
                                                               : stream->r_frame_rate;
        if (rate.num > 0 && rate.den > 0) {
            fps = av_q2d(rate);
            if (fps > 0.1 && fps < 1000.0) {
                frameDurationUs =
                    std::max<qint64>(1, static_cast<qint64>(std::llround(1'000'000.0 / fps)));
            }
        }
        return true;
    }

    QImage loadStill(const QSize &canvas)
    {
        if (!imageLoaded) {
            imageLoaded = true;
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const QSize original = reader.size();
            const QSize target = fitSize(original, canvas);
            if (!target.isEmpty()) {
                reader.setScaledSize(target);
            }
            still = reader.read();
            if (still.isNull()) {
                error = QStringLiteral("The image could not be decoded.");
            }
        }
        if (still.isNull()) {
            return {};
        }
        if (canvas.isEmpty()) {
            return still;
        }
        const QSize target = fitSize(still.size(), canvas);
        if (target.isEmpty() || target == still.size()) {
            return still;
        }
        return still.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    void seekTo(qint64 sourceUs)
    {
        if (!format || streamIndex < 0) {
            return;
        }
        const int64_t target = static_cast<int64_t>(std::max<qint64>(0, sourceUs));
        av_seek_frame(format.get(), streamIndex,
                      av_rescale_q(target, AV_TIME_BASE_Q,
                                   format->streams[streamIndex]->time_base),
                      AVSEEK_FLAG_BACKWARD);
        if (decoder) {
            avcodec_flush_buffers(decoder.get());
        }
        eof = false;
        lastDecodedUs = -1;
        lastImageUs = -1;
        lastImage = QImage();
    }

    QImage convert(const AVFrame *decoded, const QSize &canvas)
    {
        if (!decoded || decoded->width <= 0 || decoded->height <= 0) {
            return {};
        }
        QSize display(decoded->width, decoded->height);
        const AVRational sar = decoded->sample_aspect_ratio;
        if (sar.num > 0 && sar.den > 0) {
            display.setWidth(std::max(
                1, static_cast<int>(std::lround(static_cast<double>(decoded->width) * sar.num
                                                / sar.den))));
        }
        const bool quarterTurn = rotation == 90 || rotation == 270;
        const QSize rotated(quarterTurn ? display.height() : display.width(),
                            quarterTurn ? display.width() : display.height());
        const QSize target = canvas.isEmpty() ? rotated : fitSize(rotated, canvas);
        if (target.isEmpty()) {
            return {};
        }
        const QSize decodeSize(quarterTurn ? target.height() : target.width(),
                               quarterTurn ? target.width() : target.height());

        SwsPtr sws(sws_getContext(decoded->width, decoded->height,
                                  static_cast<AVPixelFormat>(decoded->format), decodeSize.width(),
                                  decodeSize.height(), AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr,
                                  nullptr, nullptr));
        if (!sws) {
            return {};
        }
        QImage image(decodeSize, QImage::Format_ARGB32);
        uint8_t *dest[4] = {image.bits(), nullptr, nullptr, nullptr};
        int stride[4] = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
        sws_scale(sws.get(), decoded->data, decoded->linesize, 0, decoded->height, dest, stride);
        if (rotation != 0) {
            image = image.transformed(QTransform().rotate(rotation), Qt::SmoothTransformation);
        }
        return image;
    }

    QImage decodeAt(qint64 sourceUs, const QSize &canvas)
    {
        if (!open()) {
            return {};
        }
        if (image) {
            return loadStill(canvas);
        }
        if (!decoder || !format) {
            return {};
        }
        const qint64 target = std::max<qint64>(0, sourceUs);
        const qint64 halfFrame = std::max<qint64>(1, frameDurationUs / 2);
        if (lastImageUs >= 0 && std::llabs(target - lastImageUs) <= halfFrame) {
            return lastImage;
        }
        const bool farAhead = target > lastDecodedUs + 2'000'000;
        const bool backwards = target < lastDecodedUs - 20'000;
        if (lastDecodedUs < 0 || farAhead || backwards || (eof && target > lastDecodedUs)) {
            seekTo(target);
        }

        QImage best = lastImage;
        qint64 bestUs = lastImageUs;
        qint64 bestDelta = bestUs >= 0 ? std::llabs(bestUs - target)
                                       : std::numeric_limits<qint64>::max();

        while (true) {
            const int readResult = av_read_frame(format.get(), packet.get());
            if (readResult < 0) {
                if (!eof) {
                    eof = true;
                    avcodec_send_packet(decoder.get(), nullptr);
                }
            } else if (packet->stream_index != streamIndex) {
                av_packet_unref(packet.get());
                continue;
            } else {
                const int sendResult = avcodec_send_packet(decoder.get(), packet.get());
                av_packet_unref(packet.get());
                if (sendResult < 0) {
                    continue;
                }
            }

            while (true) {
                const int receiveResult = avcodec_receive_frame(decoder.get(), frame.get());
                if (receiveResult == AVERROR(EAGAIN)) {
                    break;
                }
                if (receiveResult < 0) {
                    eof = true;
                    return best;
                }
                qint64 frameUs = lastDecodedUs >= 0 ? lastDecodedUs : 0;
                if (frame->best_effort_timestamp != AV_NOPTS_VALUE) {
                    frameUs = static_cast<qint64>(frame->best_effort_timestamp
                                                  * av_q2d(format->streams[streamIndex]->time_base)
                                                  * 1'000'000.0);
                }
                lastDecodedUs = frameUs;
                const qint64 delta = std::llabs(frameUs - target);
                if (delta < bestDelta) {
                    best = convert(frame.get(), canvas);
                    bestUs = frameUs;
                    bestDelta = delta;
                    lastImage = best;
                    lastImageUs = bestUs;
                }
                const bool reached = frameUs >= target;
                av_frame_unref(frame.get());
                if (reached && !best.isNull()) {
                    return best;
                }
            }
            if (readResult < 0) {
                return best;
            }
        }
    }
};

FrameDecoder::FrameDecoder(const QString &path)
    : impl_(std::make_unique<Impl>())
{
    impl_->path = path;
}

FrameDecoder::~FrameDecoder() = default;

QImage FrameDecoder::frameAt(qint64 sourceUs, const QSize &canvas)
{
    if (!impl_) {
        return {};
    }
    return impl_->decodeAt(sourceUs, canvas);
}

bool FrameDecoder::valid() const
{
    return impl_ && (impl_->decoder != nullptr || impl_->image);
}

QSize FrameDecoder::sourceSize() const
{
    return impl_ ? impl_->size : QSize();
}

double FrameDecoder::frameRate() const
{
    return impl_ ? impl_->fps : 0.0;
}

void FrameDecoder::close()
{
    if (impl_) {
        impl_->format.reset();
        impl_->decoder.reset();
        impl_->packet.reset();
        impl_->frame.reset();
        impl_->openTried = false;
        impl_->lastDecodedUs = -1;
        impl_->lastImageUs = -1;
        impl_->lastImage = QImage();
        impl_->eof = false;
    }
}

} // namespace Veyra
