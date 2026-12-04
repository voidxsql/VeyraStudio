#include "CreativeEvaluator.h"

#include "creative/EffectProcessor.h"
#include "creative/TextRenderer.h"

#include <QPainter>

#include <algorithm>
#include <cmath>

namespace Veyra {

TextLayer CreativeEvaluator::evaluateText(const CreativeClip &creative, double localFrame,
                                          double canvasScale)
{
    TextLayer text = creative.text;
    text.positionX =
        creative.animatedNumber(QStringLiteral("text.positionX"), text.positionX, localFrame);
    text.positionY =
        creative.animatedNumber(QStringLiteral("text.positionY"), text.positionY, localFrame);
    text.scaleX = creative.animatedNumber(QStringLiteral("text.scaleX"), text.scaleX, localFrame);
    text.scaleY = creative.animatedNumber(QStringLiteral("text.scaleY"), text.scaleY, localFrame);
    text.rotation =
        creative.animatedNumber(QStringLiteral("text.rotation"), text.rotation, localFrame);
    text.opacity = std::clamp(
        creative.animatedNumber(QStringLiteral("text.opacity"), text.opacity, localFrame), 0.0,
        1.0);
    text.letterSpacing = creative.animatedNumber(QStringLiteral("text.letterSpacing"),
                                                 text.letterSpacing, localFrame);
    text.fontSize = static_cast<int>(std::lround(
        creative.animatedNumber(QStringLiteral("text.fontSize"), text.fontSize, localFrame)));
    text.blur = std::max(
        0.0, creative.animatedNumber(QStringLiteral("text.blur"), text.blur, localFrame));
    // Text metrics are authored in project pixels; the render canvas may be
    // smaller, so every pixel-based metric follows the canvas scale.
    const double scale = std::max(0.01, canvasScale);
    text.fontSize = std::max(1, static_cast<int>(std::lround(text.fontSize * scale)));
    text.blur *= scale;
    text.letterSpacing *= scale;
    text.padding *= scale;
    text.outlineWidth *= scale;
    text.shadowBlur *= scale;
    text.shadowOffset *= scale;
    if (text.wrapWidth > 0) {
        text.wrapWidth = static_cast<int>(std::lround(text.wrapWidth * scale));
    }
    return text;
}

TransformState CreativeEvaluator::evaluateTransform(const CreativeClip &creative,
                                                    double localFrame)
{
    TransformState transform = creative.transform;
    transform.positionX = creative.animatedNumber(QStringLiteral("transform.positionX"),
                                                   transform.positionX, localFrame);
    transform.positionY = creative.animatedNumber(QStringLiteral("transform.positionY"),
                                                   transform.positionY, localFrame);
    transform.scaleX = creative.animatedNumber(QStringLiteral("transform.scaleX"),
                                               transform.scaleX, localFrame);
    transform.scaleY = creative.animatedNumber(QStringLiteral("transform.scaleY"),
                                               transform.scaleY, localFrame);
    transform.rotation = creative.animatedNumber(QStringLiteral("transform.rotation"),
                                                 transform.rotation, localFrame);
    transform.opacity = std::clamp(
        creative.animatedNumber(QStringLiteral("transform.opacity"), transform.opacity,
                                localFrame),
        0.0, 1.0);
    return transform;
}

MaskDef CreativeEvaluator::evaluateMask(const CreativeClip &creative, double localFrame)
{
    MaskDef mask = creative.mask;
    mask.x = creative.animatedNumber(QStringLiteral("mask.x"), mask.x, localFrame);
    mask.y = creative.animatedNumber(QStringLiteral("mask.y"), mask.y, localFrame);
    mask.width = creative.animatedNumber(QStringLiteral("mask.width"), mask.width, localFrame);
    mask.height = creative.animatedNumber(QStringLiteral("mask.height"), mask.height, localFrame);
    mask.rotation = creative.animatedNumber(QStringLiteral("mask.rotation"), mask.rotation,
                                            localFrame);
    mask.feather = std::clamp(
        creative.animatedNumber(QStringLiteral("mask.feather"), mask.feather, localFrame), 0.0,
        0.5);
    mask.opacity = std::clamp(
        creative.animatedNumber(QStringLiteral("mask.opacity"), mask.opacity, localFrame), 0.0,
        1.0);
    return mask;
}

QImage CreativeEvaluator::apply(const CreativeClip &creative, const QImage &base,
                                double localFrame, const QSize &canvas, double canvasScale)
{
    QImage image = base;
    if (image.isNull()) {
        return image;
    }
    if (!creative.effects.isEmpty()) {
        image = EffectProcessor::applyStack(image, creative.effects, localFrame, canvasScale);
    }
    if (creative.transform.enabled || std::abs(creative.transform.opacity - 1.0) > 1e-6) {
        image = EffectProcessor::applyTransform(image, evaluateTransform(creative, localFrame),
                                                1.0);
    }
    if (creative.mask.enabled) {
        EffectProcessor::applyMask(image, evaluateMask(creative, localFrame));
    }
    if (creative.text.enabled) {
        const TextLayer text = evaluateText(creative, localFrame, canvasScale);
        const auto revealIt = creative.animations.constFind(QStringLiteral("text.reveal"));
        const double reveal =
            revealIt != creative.animations.constEnd() && revealIt.value().animated
                ? revealIt.value().evaluate(localFrame)
                : 1.0;
        const QImage textImage = TextRenderer::render(text, canvas, reveal);
        QPainter painter(&image);
        painter.drawImage(0, 0, textImage);
    }
    if (creative.captionStyle.enabled && !creative.captions.isEmpty()) {
        const CaptionCue *active = nullptr;
        for (const CaptionCue &cue : creative.captions) {
            if (localFrame >= static_cast<double>(cue.startFrame)
                && localFrame < static_cast<double>(cue.endFrame)) {
                active = &cue;
                break;
            }
        }
        if (active && !active->text.isEmpty()) {
            CreativeClip captionSource;
            captionSource.text = creative.captionStyle;
            captionSource.text.enabled = true;
            captionSource.text.text = active->text;
            TextLayer caption = evaluateText(captionSource, localFrame, canvasScale);
            if (caption.wrapWidth == 0) {
                caption.wrapWidth =
                    static_cast<int>(std::lround(canvas.width() * 0.86));
            }
            const QImage captionImage = TextRenderer::render(caption, canvas);
            QPainter painter(&image);
            painter.drawImage(0, 0, captionImage);
        }
    }
    return image;
}

} // namespace Veyra
