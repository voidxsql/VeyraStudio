#include "FFmpegProbe.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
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

qint64 streamDurationMs(const AVStream *stream)
{
    if (!stream || stream->duration == AV_NOPTS_VALUE || stream->duration <= 0) {
        return -1;
    }
    const double seconds = static_cast<double>(stream->duration) * av_q2d(stream->time_base);
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return -1;
    }
    return static_cast<qint64>(std::llround(seconds * 1000.0));
}

} // namespace

void FFmpegProbe::initialize()
{
    static std::once_flag once;
    std::call_once(once, [] {
        av_log_set_level(AV_LOG_ERROR);
        avformat_network_init();
    });
}

QString FFmpegProbe::ffmpegVersion()
{
    return QString::fromLatin1(av_version_info());
}

ProbeResult FFmpegProbe::probe(const QString &filePath)
{
    ProbeResult result;
    const QFileInfo info(filePath);
    result.fileSize = info.exists() ? info.size() : -1;

    if (!info.exists()) {
        result.error = QStringLiteral("The file does not exist.");
        return result;
    }
    if (!info.isFile()) {
        result.error = QStringLiteral("The selected path is not a regular file.");
        return result;
    }
    if (!info.isReadable()) {
        result.error = QStringLiteral("The file is not readable.");
        return result;
    }

    const QByteArray encodedPath = QFile::encodeName(info.absoluteFilePath());
    AVFormatContext *rawContext = nullptr;
    const int openResult = avformat_open_input(&rawContext, encodedPath.constData(), nullptr, nullptr);
    if (openResult < 0) {
        result.error = QStringLiteral("Could not open media: %1").arg(ffmpegError(openResult));
        return result;
    }
    FormatPtr context(rawContext);

    const int streamInfoResult = avformat_find_stream_info(context.get(), nullptr);
    if (streamInfoResult < 0) {
        result.error =
            QStringLiteral("Could not read media information: %1").arg(ffmpegError(streamInfoResult));
        return result;
    }

    int videoIndex = av_find_best_stream(context.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    const int audioIndex =
        av_find_best_stream(context.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);

    const AVStream *videoStream = videoIndex >= 0 ? context->streams[videoIndex] : nullptr;
    const bool videoIsCoverArt =
        videoStream && (videoStream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
    if (videoIsCoverArt) {
        videoIndex = -1;
        videoStream = nullptr;
    }

    const AVStream *audioStream = audioIndex >= 0 ? context->streams[audioIndex] : nullptr;

    if (!videoStream && !audioStream) {
        result.error = QStringLiteral("No audio or video stream was found in this file.");
        return result;
    }

    result.ok = true;
    result.hasAudio = audioStream != nullptr;

    if (videoStream) {
        if (videoStream->codecpar->width > 0 && videoStream->codecpar->height > 0) {
            result.width = videoStream->codecpar->width;
            result.height = videoStream->codecpar->height;
        }
        result.videoCodec = QString::fromLatin1(avcodec_get_name(videoStream->codecpar->codec_id));

        AVRational rate = av_guess_frame_rate(context.get(), const_cast<AVStream *>(videoStream),
                                              nullptr);
        if (rate.num <= 0 || rate.den <= 0) {
            rate = videoStream->avg_frame_rate;
        }
        if (rate.num > 0 && rate.den > 0) {
            const double fps = av_q2d(rate);
            if (std::isfinite(fps) && fps > 0.0 && fps < 1000.0) {
                result.frameRate = fps;
            }
        }

        result.type = isImageExtension(info.suffix()) ? MediaType::Image : MediaType::Video;
    } else {
        result.type = MediaType::Audio;
    }

    if (audioStream) {
        result.audioCodec = QString::fromLatin1(avcodec_get_name(audioStream->codecpar->codec_id));
        result.audioSampleRate = audioStream->codecpar->sample_rate;
        result.audioChannels = audioStream->codecpar->ch_layout.nb_channels;
    }

    if (context->duration != AV_NOPTS_VALUE && context->duration > 0) {
        result.durationMs = static_cast<qint64>(
            std::llround(static_cast<double>(context->duration) * 1000.0 / AV_TIME_BASE));
    } else {
        qint64 best = -1;
        for (unsigned int i = 0; i < context->nb_streams; ++i) {
            best = std::max(best, streamDurationMs(context->streams[i]));
        }
        result.durationMs = best;
    }

    if (result.type == MediaType::Image) {
        result.frameRate = 0.0;
    }

    return result;
}

} // namespace Veyra
