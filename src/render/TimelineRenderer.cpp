#include "TimelineRenderer.h"

#include "CreativeEvaluator.h"
#include "FrameDecoder.h"
#include "creative/TransitionProcessor.h"

#include <QHash>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <limits>

namespace Veyra {
namespace {

QImage blackCanvas(const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(Qt::black);
    return image;
}

QImage transparentCanvas(const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    return image;
}

QImage placeOnCanvas(const QImage &source, const QSize &canvas)
{
    if (source.isNull()) {
        return {};
    }
    if (source.size() == canvas) {
        return source.convertToFormat(QImage::Format_ARGB32);
    }
    QImage result = transparentCanvas(canvas);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QRect target(QPoint((canvas.width() - source.width()) / 2,
                              (canvas.height() - source.height()) / 2),
                       source.size());
    painter.drawImage(target, source);
    return result;
}

qint64 sourceUsAt(const RenderLayer &layer, qint64 frame)
{
    const qint64 span = std::max<qint64>(1, layer.sourceOutUs - layer.sourceInUs);
    const qint64 duration = layer.durationFrames();
    const double fraction =
        std::clamp(static_cast<double>(frame - layer.startFrame) / duration, 0.0, 1.0);
    if (layer.creative.speed.enabled && !layer.creative.speed.points.isEmpty()) {
        return layer.creative.speed.mapToSourceUs(layer.sourceInUs, layer.sourceOutUs, fraction);
    }
    return std::clamp<qint64>(layer.sourceInUs + static_cast<qint64>(std::llround(fraction * span)),
                              layer.sourceInUs, layer.sourceInUs + span - 1);
}

qint64 sourceUsAt(const RenderTransition &transition, qint64 frame)
{
    const qint64 partnerFrame = transition.partnerFrameAt(frame);
    const qint64 span =
        std::max<qint64>(1, transition.partnerSourceOutUs - transition.partnerSourceInUs);
    const qint64 duration =
        std::max<qint64>(1, transition.partnerEndFrame - transition.partnerStartFrame);
    const double fraction = std::clamp(
        static_cast<double>(partnerFrame - transition.partnerStartFrame) / duration, 0.0, 1.0);
    if (transition.partnerCreative.speed.enabled
        && !transition.partnerCreative.speed.points.isEmpty()) {
        return transition.partnerCreative.speed.mapToSourceUs(
            transition.partnerSourceInUs, transition.partnerSourceOutUs, fraction);
    }
    return std::clamp<qint64>(
        transition.partnerSourceInUs
            + static_cast<qint64>(std::llround(fraction * span)),
        transition.partnerSourceInUs, transition.partnerSourceInUs + span - 1);
}

QString cacheKey(const QString &path, const QString &owner, qint64 sourceUs,
                 const QSize &size)
{
    // The path is part of the key so relinking a clip to a different file can
    // never surface a frame from the old source.
    return path + QLatin1Char('|') + owner + QLatin1Char('|') + QString::number(sourceUs)
           + QLatin1Char('|') + QString::number(size.width()) + QLatin1Char('x')
           + QString::number(size.height());
}

} // namespace

struct RenderSession::Impl {
    struct CacheEntry {
        QImage image;
        qint64 bytes = 0;
        quint64 used = 0;
    };
    struct DecoderEntry {
        std::shared_ptr<FrameDecoder> decoder;
        quint64 lastFrame = 0;
    };

    static constexpr int kMaxDecoders = 12;
    static constexpr quint64 kIdleFramesBeforeClose = 240;

    qint64 budgetBytes = 192LL * 1024 * 1024;
    QHash<QString, CacheEntry> cache;
    qint64 cacheBytes = 0;
    quint64 tick = 0;
    quint64 frameTick = 0;
    QHash<QString, DecoderEntry> decoders;
    RenderSessionStats stats;

    void beginFrame() { ++frameTick; }

    /// Closes decoders that have not been used for a while and caps the total,
    /// so a long editing session cannot accumulate one FFmpeg context per clip
    /// ever opened.
    void endFrame()
    {
        for (auto it = decoders.begin(); it != decoders.end();) {
            if (frameTick - it.value().lastFrame > kIdleFramesBeforeClose) {
                it = decoders.erase(it);
            } else {
                ++it;
            }
        }
        while (decoders.size() > kMaxDecoders) {
            QString victim;
            quint64 oldest = std::numeric_limits<quint64>::max();
            for (auto it = decoders.constBegin(); it != decoders.constEnd(); ++it) {
                if (it.value().lastFrame < oldest) {
                    oldest = it.value().lastFrame;
                    victim = it.key();
                }
            }
            if (victim.isEmpty()) {
                break;
            }
            decoders.remove(victim);
        }
        stats.openDecoders = decoders.size();
    }

    void evictToBudget()
    {
        while (cacheBytes > budgetBytes && !cache.isEmpty()) {
            QString victim;
            quint64 oldest = std::numeric_limits<quint64>::max();
            for (auto it = cache.constBegin(); it != cache.constEnd(); ++it) {
                if (it.value().used < oldest) {
                    oldest = it.value().used;
                    victim = it.key();
                }
            }
            if (victim.isEmpty()) {
                break;
            }
            cacheBytes -= cache.value(victim).bytes;
            cache.remove(victim);
        }
    }

    QImage decode(const QString &owner, const QString &path, qint64 sourceUs,
                  const QSize &canvas)
    {
        const QString key = cacheKey(path, owner, sourceUs, canvas);
        const auto cached = cache.constFind(key);
        if (cached != cache.constEnd()) {
            CacheEntry entry = cached.value();
            entry.used = ++tick;
            cache.insert(key, entry);
            ++stats.cacheHits;
            stats.cacheBytes = cacheBytes;
            return entry.image;
        }
        ++stats.cacheMisses;

        const QString decoderKey = owner + QLatin1Char('|') + path;
        auto &entry = decoders[decoderKey];
        if (!entry.decoder) {
            entry.decoder = std::make_shared<FrameDecoder>(path);
        }
        entry.lastFrame = frameTick;
        stats.openDecoders = decoders.size();
        QImage image = entry.decoder->frameAt(sourceUs, canvas);
        if (image.isNull()) {
            return {};
        }
        image = placeOnCanvas(image, canvas);
        ++stats.decodedFrames;
        if (image.isNull()) {
            return {};
        }
        const qint64 bytes = static_cast<qint64>(image.sizeInBytes());
        if (bytes <= budgetBytes) {
            CacheEntry entry;
            entry.image = image;
            entry.bytes = bytes;
            entry.used = ++tick;
            cache.insert(key, entry);
            cacheBytes += bytes;
            evictToBudget();
        }
        stats.cacheBytes = cacheBytes;
        return image;
    }

    QImage partnerImage(const RenderTransition &transition, qint64 frame, const QSize &canvas,
                        double canvasScale)
    {
        if (!transition.hasPartner || transition.partnerPath.isEmpty()) {
            return blackCanvas(canvas);
        }
        const QString owner = transition.partnerClipId + QStringLiteral("@partner");
        QImage raw =
            decode(owner, transition.partnerPath, sourceUsAt(transition, frame), canvas);
        if (raw.isNull()) {
            return blackCanvas(canvas);
        }
        return CreativeEvaluator::apply(transition.partnerCreative, raw,
                                        transition.partnerLocalFrameAt(frame), canvas,
                                        canvasScale);
    }

    QImage layerImage(const RenderLayer &layer, qint64 frame, const QSize &canvas,
                      double canvasScale)
    {
        if (layer.path.isEmpty()) {
            return {};
        }
        const qint64 sourceUs = sourceUsAt(layer, frame);
        QImage raw = decode(layer.clipId, layer.path, sourceUs, canvas);
        if (raw.isNull()) {
            return {};
        }
        const double localFrame = static_cast<double>(frame - layer.startFrame);
        return CreativeEvaluator::apply(layer.creative, raw, localFrame, canvas, canvasScale);
    }
};

RenderSession::RenderSession(int cacheBudgetMb)
    : impl_(std::make_unique<Impl>())
{
    impl_->budgetBytes = std::max<qint64>(0, static_cast<qint64>(cacheBudgetMb)) * 1024 * 1024;
}

RenderSession::~RenderSession() = default;

QImage RenderSession::render(const RenderPlan &plan, qint64 frame, const QSize &outputSize)
{
    const QSize canvas = outputSize.isValid() && !outputSize.isEmpty() ? outputSize : plan.canvas;
    if (canvas.isEmpty()) {
        return {};
    }
    QImage result = blackCanvas(canvas);
    impl_->beginFrame();
    const auto layers = plan.layersAt(frame);
    if (layers.isEmpty()) {
        impl_->endFrame();
        return result;
    }
    const double canvasScale =
        plan.canvas.height() > 0 ? static_cast<double>(canvas.height()) / plan.canvas.height()
                                 : 1.0;

    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    for (const RenderLayer *layer : layers) {
        QImage image = impl_->layerImage(*layer, frame, canvas, canvasScale);
        if (image.isNull()) {
            continue;
        }
        if (layer->transitionIn.has_value()
            && layer->transitionIn->activeAt(frame)) {
            const RenderTransition &transition = *layer->transitionIn;
            const QImage partner = impl_->partnerImage(transition, frame, canvas, canvasScale);
            image = TransitionProcessor::composite(image, partner, transition.def,
                                                   transition.progressAt(frame), canvas);
        }
        if (layer->transitionOut.has_value()
            && layer->transitionOut->activeAt(frame)) {
            const RenderTransition &transition = *layer->transitionOut;
            const QImage incoming = transition.hasPartner
                                        ? impl_->partnerImage(transition, frame, canvas,
                                                              canvasScale)
                                        : QImage();
            image = TransitionProcessor::compositeOutgoing(image, incoming, transition.def,
                                                           transition.progressAt(frame), canvas);
        }
        painter.drawImage(0, 0, image);
    }
    painter.end();
    impl_->endFrame();
    return result;
}

void RenderSession::invalidateCache()
{
    impl_->cache.clear();
    impl_->cacheBytes = 0;
    impl_->stats.cacheBytes = 0;
}

void RenderSession::releaseDecoders()
{
    impl_->decoders.clear();
    impl_->stats.openDecoders = 0;
}

RenderSessionStats RenderSession::stats() const
{
    RenderSessionStats stats = impl_->stats;
    stats.cacheBytes = impl_->cacheBytes;
    stats.openDecoders = impl_->decoders.size();
    return stats;
}

} // namespace Veyra
