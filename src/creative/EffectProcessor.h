#pragma once

#include "CreativeTypes.h"

#include <QImage>
#include <QSize>

namespace Veyra {

/// CPU implementation of every effect in the catalogue. Images are ARGB32 with
/// transparent letterbox areas so the renderer can composite layers cleanly.
class EffectProcessor
{
public:
    /// Applies the stack in declaration order. Disabled effects are skipped.
    static QImage applyStack(const QImage &input, const QVector<EffectInstance> &effects,
                             double localFrame, double pixelScale = 1.0);
    static QImage applyEffect(const QImage &input, const EffectInstance &effect,
                              double localFrame, double pixelScale = 1.0);

    /// Scales, rotates, flips, crops, and offsets an already canvas-sized layer.
    static QImage applyTransform(const QImage &input, const TransformState &transform,
                                 double opacity);

    /// Multiplies the layer alpha by a rectangle/ellipse/polygon mask.
    static void applyMask(QImage &image, const MaskDef &mask);

    /// Reusable gaussian blur for transitions and presets.
    static QImage blur(const QImage &input, double radius);
};

} // namespace Veyra
