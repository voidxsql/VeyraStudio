#pragma once

#include "creative/CreativeTypes.h"

#include <QImage>
#include <QSize>

namespace Veyra {

/// Evaluates the animated part of a clip's creative state at one local frame
/// and runs the same effect, transform, mask and text stack in preview and
/// export. Keeping this in one place is what makes the two pictures match.
class CreativeEvaluator
{
public:
    static TextLayer evaluateText(const CreativeClip &creative, double localFrame,
                                  double canvasScale);
    static TransformState evaluateTransform(const CreativeClip &creative, double localFrame);
    static MaskDef evaluateMask(const CreativeClip &creative, double localFrame);

    /// Applies effects, transform, mask and text to a canvas-sized layer.
    static QImage apply(const CreativeClip &creative, const QImage &base, double localFrame,
                        const QSize &canvas, double canvasScale = 1.0);
};

} // namespace Veyra
