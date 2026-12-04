#pragma once

#include "RenderPlan.h"

#include <QImage>
#include <QSize>

#include <memory>

namespace Veyra {

struct RenderSessionStats {
    int decodedFrames = 0;
    int cacheHits = 0;
    int cacheMisses = 0;
    qint64 cacheBytes = 0;
    int openDecoders = 0;
};

/// Draws a RenderPlan frame by frame. The session owns decoder state and a
/// bounded raw-frame cache, so sequential playback and export reuse both the
/// decoder and the pixels instead of reopening the file for every frame.
///
/// One session belongs to one thread. The plan is immutable, so a second
/// session can render the same plan on another thread without coordination.
class RenderSession
{
public:
    explicit RenderSession(int cacheBudgetMb = 192);
    ~RenderSession();

    RenderSession(const RenderSession &) = delete;
    RenderSession &operator=(const RenderSession &) = delete;

    /// Renders `frame` at `outputSize` (defaults to the plan canvas).
    QImage render(const RenderPlan &plan, qint64 frame,
                  const QSize &outputSize = QSize());

    void invalidateCache();
    void releaseDecoders();

    [[nodiscard]] RenderSessionStats stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace Veyra
