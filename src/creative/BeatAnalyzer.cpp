#include "BeatAnalyzer.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace Veyra {
namespace {

constexpr int kAnalysisRate = 22050;
constexpr int kHop = 512;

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

} // namespace

BeatAnalysis BeatAnalyzer::analyze(const QString &filePath, double sensitivity, QString *error)
{
    BeatAnalysis analysis;
    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return BeatAnalysis{};
    };

    const QFileInfo info(filePath);
    if (!info.exists() || !info.isReadable()) {
        return fail(QStringLiteral("The audio file is missing or unreadable."));
    }

    AVFormatContext *raw = nullptr;
    if (avformat_open_input(&raw, QFile::encodeName(info.absoluteFilePath()).constData(), nullptr,
                            nullptr)
        < 0) {
        return fail(QStringLiteral("FFmpeg could not open the audio file."));
    }
    FormatPtr format(raw);
    if (avformat_find_stream_info(format.get(), nullptr) < 0) {
        return fail(QStringLiteral("FFmpeg could not read the audio stream information."));
    }
    const int streamIndex =
        av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (streamIndex < 0) {
        return fail(QStringLiteral("The file has no audio stream."));
    }
    const AVStream *stream = format->streams[streamIndex];
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        return fail(QStringLiteral("No decoder is available for this audio stream."));
    }
    CodecPtr decoder(avcodec_alloc_context3(codec));
    if (!decoder || avcodec_parameters_to_context(decoder.get(), stream->codecpar) < 0
        || avcodec_open2(decoder.get(), codec, nullptr) < 0) {
        return fail(QStringLiteral("The audio decoder could not be opened."));
    }

    AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_MONO;
    SwrContext *rawSwr = nullptr;
    swr_alloc_set_opts2(&rawSwr, &outLayout, AV_SAMPLE_FMT_FLT, kAnalysisRate,
                        &decoder->ch_layout, decoder->sample_fmt, decoder->sample_rate, 0,
                        nullptr);
    if (!rawSwr || swr_init(rawSwr) < 0) {
        if (rawSwr) {
            swr_free(&rawSwr);
        }
        return fail(QStringLiteral("The audio resampler could not be initialised."));
    }
    SwrPtr resampler(rawSwr);

    std::vector<float> mono;
    PacketPtr packet(av_packet_alloc());
    FramePtr frame(av_frame_alloc());
    std::vector<float> converted(kAnalysisRate * 4);
    bool finished = false;
    while (!finished) {
        const int readResult = av_read_frame(format.get(), packet.get());
        AVCodecContext *decoderPtr = decoder.get();
        if (readResult < 0) {
            avcodec_send_packet(decoderPtr, nullptr);
        } else if (packet->stream_index != streamIndex) {
            av_packet_unref(packet.get());
            continue;
        } else {
            avcodec_send_packet(decoderPtr, packet.get());
            av_packet_unref(packet.get());
        }
        while (true) {
            const int receiveResult = avcodec_receive_frame(decoderPtr, frame.get());
            if (receiveResult == AVERROR(EAGAIN)) {
                break;
            }
            if (receiveResult == AVERROR_EOF) {
                finished = true;
                break;
            }
            if (receiveResult < 0) {
                finished = true;
                break;
            }
            const int capacity = static_cast<int>(converted.size());
            uint8_t *outPlanes[1] = {reinterpret_cast<uint8_t *>(converted.data())};
            const int written =
                swr_convert(resampler.get(), outPlanes, capacity,
                            const_cast<const uint8_t **>(frame->data),
                            frame->nb_samples);
            if (written > 0) {
                mono.insert(mono.end(), converted.begin(), converted.begin() + written);
            }
            av_frame_unref(frame.get());
        }
    }

    if (mono.size() < static_cast<size_t>(kHop * 4)) {
        return fail(QStringLiteral("The audio is too short to analyse."));
    }

    // Energy per hop and a positive-difference onset envelope.
    const int hops = static_cast<int>(mono.size() / kHop);
    std::vector<double> rms(static_cast<size_t>(hops), 0.0);
    for (int i = 0; i < hops; ++i) {
        double sum = 0.0;
        for (int j = 0; j < kHop; ++j) {
            const double sample = mono[static_cast<size_t>(i * kHop + j)];
            sum += sample * sample;
        }
        rms[static_cast<size_t>(i)] = std::sqrt(sum / kHop);
    }
    std::vector<double> flux(static_cast<size_t>(hops), 0.0);
    for (int i = 1; i < hops; ++i) {
        flux[static_cast<size_t>(i)] =
            std::max(0.0, rms[static_cast<size_t>(i)] - rms[static_cast<size_t>(i - 1)]);
    }

    const double clampedSensitivity = std::clamp(sensitivity, 0.0, 1.0);
    const double thresholdFactor = 2.2 - clampedSensitivity * 1.5; // 2.2 .. 0.7
    const int window = 12;
    std::vector<int> peaks;
    for (int i = 1; i + 1 < hops; ++i) {
        double localSum = 0.0;
        int count = 0;
        for (int j = std::max(0, i - window); j <= std::min(hops - 1, i + window); ++j) {
            localSum += flux[static_cast<size_t>(j)];
            ++count;
        }
        const double localMean = count > 0 ? localSum / count : 0.0;
        const double value = flux[static_cast<size_t>(i)];
        if (value <= 0.0 || value < localMean * thresholdFactor) {
            continue;
        }
        if (value < flux[static_cast<size_t>(i - 1)] || value < flux[static_cast<size_t>(i + 1)]) {
            continue;
        }
        // Do not place markers closer than 120 ms; keep the strongest.
        if (!peaks.empty()) {
            const int gap = i - peaks.back();
            if (gap * kHop < kAnalysisRate * 0.12) {
                if (value > flux[static_cast<size_t>(peaks.back())]) {
                    peaks.back() = i;
                }
                continue;
            }
        }
        peaks.push_back(i);
    }

    // Tempo estimate from autocorrelation of the onset envelope.
    const double minLag = 0.28; // 214 BPM
    const double maxLag = 1.6;  // 37 BPM
    const int minLagHops = std::max(1, static_cast<int>(minLag * kAnalysisRate / kHop));
    const int maxLagHops = std::max(minLagHops + 1,
                                    static_cast<int>(maxLag * kAnalysisRate / kHop));
    double bestScore = 0.0;
    int bestLag = 0;
    std::vector<double> scores(static_cast<size_t>(maxLagHops + 2), 0.0);
    for (int lag = minLagHops; lag <= maxLagHops && lag < hops; ++lag) {
        double score = 0.0;
        for (int i = 0; i + lag < hops; ++i) {
            score += flux[static_cast<size_t>(i)] * flux[static_cast<size_t>(i + lag)];
        }
        scores[static_cast<size_t>(lag)] = score;
        if (score > bestScore) {
            bestScore = score;
            bestLag = lag;
        }
    }
    if (bestLag > 0) {
        // Autocorrelation naturally locks onto every second beat when the
        // click spacing is not an integer number of hops. If half the winning
        // lag correlates nearly as well, the faster tempo is the real one.
        const int half = bestLag / 2;
        if (half >= minLagHops && scores[static_cast<size_t>(half)] >= bestScore * 0.4) {
            bestLag = half;
        }
        const double seconds = static_cast<double>(bestLag) * kHop / kAnalysisRate;
        analysis.bpm = std::clamp(60.0 / seconds, 40.0, 220.0);
    }

    double maxFlux = 0.0;
    for (double value : flux) {
        maxFlux = std::max(maxFlux, value);
    }
    for (int index : peaks) {
        BeatMarker marker;
        marker.timeUs = static_cast<qint64>(static_cast<double>(index) * kHop / kAnalysisRate
                                            * 1'000'000.0);
        marker.strength =
            maxFlux > 0.0 ? std::clamp(flux[static_cast<size_t>(index)] / maxFlux, 0.0, 1.0)
                          : 0.5;
        analysis.markers.append(marker);
    }
    analysis.sensitivity = clampedSensitivity;
    if (analysis.markers.isEmpty()) {
        // A usable fallback: a regular grid at the estimated tempo. This is
        // explicitly approximate and is replaced by manual correction.
        const double bpm = analysis.bpm > 0.0 ? analysis.bpm : 120.0;
        const double intervalUs = 60.0 / bpm * 1'000'000.0;
        const double durationUs = static_cast<double>(mono.size()) / kAnalysisRate * 1'000'000.0;
        for (double time = 0.0; time < durationUs; time += intervalUs) {
            BeatMarker marker;
            marker.timeUs = static_cast<qint64>(time);
            marker.strength = 0.3;
            analysis.markers.append(marker);
        }
    }
    analysis.markers.erase(
        std::remove_if(analysis.markers.begin(), analysis.markers.end(),
                       [](const BeatMarker &marker) { return marker.timeUs < 0; }),
        analysis.markers.end());
    return analysis;
}

} // namespace Veyra
