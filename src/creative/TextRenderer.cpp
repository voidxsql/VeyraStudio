#include "TextRenderer.h"

#include "EffectProcessor.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>

#include <cmath>

namespace Veyra {

QStringList TextRenderer::availableFamilies()
{
    return QFontDatabase::families();
}

QString TextRenderer::resolveFamily(const QString &requested)
{
    const QStringList families = QFontDatabase::families();
    if (!requested.isEmpty() && families.contains(requested, Qt::CaseInsensitive)) {
        return requested;
    }
    static const QStringList fallbacks = {
        QStringLiteral("Inter"),        QStringLiteral("DejaVu Sans"),
        QStringLiteral("Noto Sans"),    QStringLiteral("Liberation Sans"),
        QStringLiteral("Cantarell"),    QStringLiteral("Sans Serif"),
    };
    for (const QString &candidate : fallbacks) {
        if (families.contains(candidate, Qt::CaseInsensitive)) {
            return candidate;
        }
    }
    return families.isEmpty() ? QStringLiteral("Sans Serif") : families.first();
}

namespace {

QStringList wrapLines(const QStringList &source, const QFontMetricsF &metrics, double maxWidth)
{
    if (maxWidth <= 1.0) {
        return source;
    }
    QStringList result;
    for (const QString &paragraph : source) {
        if (metrics.horizontalAdvance(paragraph) <= maxWidth) {
            result.append(paragraph);
            continue;
        }
        QString current;
        for (const QString &word : paragraph.split(QLatin1Char(' '))) {
            const QString candidate = current.isEmpty() ? word : current + QLatin1Char(' ') + word;
            if (!current.isEmpty() && metrics.horizontalAdvance(candidate) > maxWidth) {
                result.append(current);
                current = word;
            } else {
                current = candidate;
            }
        }
        if (!current.isEmpty()) {
            result.append(current);
        }
    }
    return result.isEmpty() ? QStringList{QString()} : result;
}

} // namespace

QImage TextRenderer::render(const TextLayer &layer, const QSize &canvas, double reveal)
{
    QImage output(canvas, QImage::Format_ARGB32);
    output.fill(Qt::transparent);
    if (!layer.enabled || canvas.isEmpty()) {
        return output;
    }

    QString text = layer.text;
    if (reveal < 1.0) {
        const int count = std::clamp(static_cast<int>(std::ceil(text.size() * reveal)), 0,
                                     static_cast<int>(text.size()));
        text = text.left(count);
    }
    if (text.isEmpty()) {
        return output;
    }

    QFont font(resolveFamily(layer.fontFamily));
    font.setPixelSize(std::max(1, layer.fontSize));
    font.setWeight(static_cast<QFont::Weight>(std::clamp(layer.fontWeight, 1, 1000)));
    font.setItalic(layer.italic);
    font.setLetterSpacing(QFont::AbsoluteSpacing, layer.letterSpacing);

    const QFontMetricsF metrics(font);
    const double wrap = layer.wrapWidth > 0
                            ? layer.wrapWidth
                            : (layer.boxWidth > 0 ? layer.boxWidth * canvas.width() : 0.0);
    const QStringList lines = wrapLines(text.split(QLatin1Char('\n')), metrics, wrap);
    const double lineHeight = metrics.height() * std::max(0.5, layer.lineSpacing);
    double maxWidth = 0.0;
    for (const QString &line : lines) {
        maxWidth = std::max(maxWidth, metrics.horizontalAdvance(line));
    }
    const double totalHeight = lineHeight * lines.size();

    QPainter painter(&output);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setOpacity(std::clamp(layer.opacity, 0.0, 1.0));

    painter.translate(layer.positionX * canvas.width(), layer.positionY * canvas.height());
    painter.rotate(layer.rotation);
    painter.scale(layer.scaleX, layer.scaleY);

    // Background box.
    if (layer.backgroundColor.alpha() > 0 && layer.backgroundOpacity > 0.0) {
        const double padding = layer.padding;
        const double boxWidth =
            layer.boxWidth > 0 ? layer.boxWidth * canvas.width() : maxWidth + padding * 2.0;
        const double boxHeight =
            layer.boxHeight > 0 ? layer.boxHeight * canvas.height() : totalHeight + padding * 2.0;
        QColor background = layer.backgroundColor;
        background.setAlphaF(
            std::clamp(background.alphaF() * layer.backgroundOpacity, 0.0, 1.0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(background);
        painter.drawRoundedRect(QRectF(-boxWidth / 2.0, -boxHeight / 2.0, boxWidth, boxHeight),
                                8.0, 8.0);
    }

    const auto alignmentOffset = [&](const QString &line) {
        const double width = metrics.horizontalAdvance(line);
        if (layer.alignment == QLatin1String("left")) {
            return -maxWidth / 2.0;
        }
        if (layer.alignment == QLatin1String("right")) {
            return maxWidth / 2.0 - width;
        }
        return -width / 2.0;
    };

    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        if (line.isEmpty()) {
            continue;
        }
        const double baseline = -totalHeight / 2.0 + metrics.ascent() + i * lineHeight;
        const double x = alignmentOffset(line);

        if (layer.shadowEnabled && layer.shadowBlur >= 0.0) {
            QColor shadow = layer.shadowColor;
            const double blur = layer.shadowBlur;
            if (blur <= 1.0) {
                painter.setPen(shadow);
                painter.drawText(QPointF(x + layer.shadowOffset.x(),
                                         baseline + layer.shadowOffset.y()),
                                 line);
            } else {
                // Cheap but effective soft shadow: several offset copies with
                // decreasing alpha. This keeps text rendering deterministic and
                // cheap on the target integrated GPU.
                const int copies = std::clamp(static_cast<int>(blur / 2.0), 4, 24);
                for (int c = 0; c < copies; ++c) {
                    const double angle = (2.0 * M_PI * c) / copies;
                    const double radius = blur * (0.35 + 0.65 * (c % 3) / 2.0);
                    QColor tint = shadow;
                    tint.setAlphaF(shadow.alphaF() * 0.10);
                    painter.setPen(tint);
                    painter.drawText(QPointF(x + layer.shadowOffset.x() + std::cos(angle) * radius,
                                             baseline + layer.shadowOffset.y()
                                                 + std::sin(angle) * radius),
                                     line);
                }
            }
        }

        if (layer.outlineEnabled && layer.outlineWidth > 0.0) {
            QPainterPath path;
            path.addText(QPointF(x, baseline), font, line);
            QPen pen(layer.outlineColor, layer.outlineWidth * 2.0);
            pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        }

        painter.setPen(layer.color);
        painter.drawText(QPointF(x, baseline), line);
    }
    painter.end();
    if (layer.blur > 0.5) {
        output = EffectProcessor::blur(output, layer.blur);
    }
    return output;
}

} // namespace Veyra
