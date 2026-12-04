#pragma once

#include <QImage>
#include <QString>
#include <QVector>

namespace Veyra {

/// FFmpeg-backed still and waveform extraction. Nothing here decodes media on
/// the UI thread; callers run these functions on a bounded worker pool.
class MediaDecode
{
public:
    /// Decodes a representative frame near the start of a video and scales it
    /// to `maxWidth`, keeping the source aspect ratio.
    static QImage videoThumbnail(const QString &filePath, int maxWidth, QString *error);

    /// Loads an image through QImageReader at a reduced size.
    static QImage imageThumbnail(const QString &filePath, int maxWidth, QString *error);

    /// Decodes the first audio stream and returns per-bucket peak amplitudes in
    /// [0, 1]. The peaks are computed from real decoded samples, never synthetic.
    static QVector<float> waveform(const QString &filePath, int buckets, QString *error);
};

} // namespace Veyra
