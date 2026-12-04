#pragma once

#include "CreativeTypes.h"

#include <QImage>
#include <QSize>
#include <QString>

namespace Veyra {

/// Renders a text layer with QPainter using real system fonts. The caller
/// supplies a text layer whose animated properties have already been
/// evaluated. `reveal` in [0,1] implements the typewriter preset.
class TextRenderer
{
public:
    static QImage render(const TextLayer &layer, const QSize &canvas, double reveal = 1.0);
    static QString resolveFamily(const QString &requested);
    static QStringList availableFamilies();
};

} // namespace Veyra
