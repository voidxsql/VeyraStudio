#pragma once

#include <QImage>
#include <QSize>
#include <QString>

#include <memory>

namespace Veyra {

/// Decodes one source at requested timestamps while keeping its container and
/// codec open. Forward playback reuses the decoder sequentially; a seek only
/// happens when the requested timestamp moves backwards or jumps far ahead.
/// One instance owns decoder state and must be used from a single thread.
class FrameDecoder
{
public:
    explicit FrameDecoder(const QString &path);
    ~FrameDecoder();

    FrameDecoder(const FrameDecoder &) = delete;
    FrameDecoder &operator=(const FrameDecoder &) = delete;

    /// Returns the frame nearest `sourceUs`, scaled to fit `canvas` while
    /// preserving the source aspect ratio and display orientation. The result
    /// has transparent letterboxing only when the caller requests a canvas;
    /// this method returns the fitted picture itself.
    QImage frameAt(qint64 sourceUs, const QSize &canvas);

    [[nodiscard]] bool valid() const;
    [[nodiscard]] QSize sourceSize() const;
    [[nodiscard]] double frameRate() const;
    [[nodiscard]] const QString &error() const { return error_; }

    void close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    QString error_;
};

} // namespace Veyra
