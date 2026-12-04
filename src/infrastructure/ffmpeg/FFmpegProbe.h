#pragma once

#include "core/MediaAsset.h"

#include <QString>

namespace Veyra {

struct ProbeResult {
    bool ok = false;
    QString error;
    MediaType type = MediaType::Unknown;
    qint64 durationMs = -1;
    int width = 0;
    int height = 0;
    double frameRate = 0.0;
    bool hasAudio = false;
    QString videoCodec;
    QString audioCodec;
    int audioSampleRate = 0;
    int audioChannels = 0;
    qint64 fileSize = -1;
};

/// Header-only FFmpeg probing. It never decodes frames and never loads media
/// data into memory; it opens the container, reads stream metadata, and closes.
class FFmpegProbe
{
public:
    static void initialize();
    static ProbeResult probe(const QString &filePath);
    static QString ffmpegVersion();
};

} // namespace Veyra
