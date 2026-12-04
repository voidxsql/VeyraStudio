#include "TransitionProcessor.h"

#include "EffectProcessor.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace Veyra {
namespace {

QImage canvasLike(const QSize &size, const QColor &color)
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(color);
    return image;
}

QImage normalized(const QImage &image, const QSize &size)
{
    if (image.size() == size && image.format() == QImage::Format_ARGB32) {
        return image;
    }
    QImage result(size, QImage::Format_ARGB32);
    result.fill(Qt::transparent);
    if (!image.isNull()) {
        QPainter painter(&result);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(QRect(QPoint(0, 0), size), image);
    }
    return result;
}

QImage blend(const QImage &base, const QImage &overlay, double opacity)
{
    QImage result = normalized(base, base.size());
    QPainter painter(&result);
    painter.setOpacity(std::clamp(opacity, 0.0, 1.0));
    painter.drawImage(0, 0, overlay);
    return result;
}

QImage overBlack(const QImage &image, double opacity)
{
    QImage result = canvasLike(image.size(), Qt::black);
    QPainter painter(&result);
    painter.setOpacity(std::clamp(opacity, 0.0, 1.0));
    painter.drawImage(0, 0, image);
    return result;
}

QImage overWhite(const QImage &image, double opacity)
{
    QImage result = canvasLike(image.size(), Qt::white);
    QPainter painter(&result);
    painter.setOpacity(std::clamp(opacity, 0.0, 1.0));
    painter.drawImage(0, 0, image);
    return result;
}

QImage scaled(const QImage &image, double scale, double opacity)
{
    QImage result = canvasLike(image.size(), Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setOpacity(std::clamp(opacity, 0.0, 1.0));
    painter.translate(result.width() / 2.0, result.height() / 2.0);
    painter.scale(scale, scale);
    painter.translate(-result.width() / 2.0, -result.height() / 2.0);
    painter.drawImage(0, 0, image);
    return result;
}

} // namespace

QStringList TransitionProcessor::types()
{
    return {
        QStringLiteral("crossDissolve"), QStringLiteral("fadeIn"),
        QStringLiteral("fadeOut"),       QStringLiteral("dipToBlack"),
        QStringLiteral("dipToWhite"),    QStringLiteral("wipeLeft"),
        QStringLiteral("wipeRight"),     QStringLiteral("wipeUp"),
        QStringLiteral("wipeDown"),      QStringLiteral("slideLeft"),
        QStringLiteral("slideRight"),    QStringLiteral("zoomIn"),
        QStringLiteral("zoomOut"),       QStringLiteral("blurTransition"),
        QStringLiteral("flashTransition"), QStringLiteral("push"),
        QStringLiteral("slideUp"),       QStringLiteral("slideDown"),
        QStringLiteral("iris"),          QStringLiteral("diagonalWipe"),
    };
}

QString TransitionProcessor::label(const QString &type)
{
    if (type == QLatin1String("crossDissolve")) {
        return QStringLiteral("Cross Dissolve");
    }
    if (type == QLatin1String("fadeIn")) {
        return QStringLiteral("Fade In");
    }
    if (type == QLatin1String("fadeOut")) {
        return QStringLiteral("Fade Out");
    }
    if (type == QLatin1String("dipToBlack")) {
        return QStringLiteral("Dip to Black");
    }
    if (type == QLatin1String("dipToWhite")) {
        return QStringLiteral("Dip to White");
    }
    if (type == QLatin1String("wipeLeft")) {
        return QStringLiteral("Wipe Left");
    }
    if (type == QLatin1String("wipeRight")) {
        return QStringLiteral("Wipe Right");
    }
    if (type == QLatin1String("wipeUp")) {
        return QStringLiteral("Wipe Up");
    }
    if (type == QLatin1String("wipeDown")) {
        return QStringLiteral("Wipe Down");
    }
    if (type == QLatin1String("slideLeft")) {
        return QStringLiteral("Slide Left");
    }
    if (type == QLatin1String("slideRight")) {
        return QStringLiteral("Slide Right");
    }
    if (type == QLatin1String("zoomIn")) {
        return QStringLiteral("Zoom In");
    }
    if (type == QLatin1String("zoomOut")) {
        return QStringLiteral("Zoom Out");
    }
    if (type == QLatin1String("blurTransition")) {
        return QStringLiteral("Blur Transition");
    }
    if (type == QLatin1String("flashTransition")) {
        return QStringLiteral("Flash Transition");
    }
    if (type == QLatin1String("push")) {
        return QStringLiteral("Push");
    }
    if (type == QLatin1String("slideUp")) {
        return QStringLiteral("Slide Up");
    }
    if (type == QLatin1String("slideDown")) {
        return QStringLiteral("Slide Down");
    }
    if (type == QLatin1String("iris")) {
        return QStringLiteral("Iris");
    }
    if (type == QLatin1String("diagonalWipe")) {
        return QStringLiteral("Diagonal Wipe");
    }
    return type;
}

QImage TransitionProcessor::composite(const QImage &currentInput, const QImage &previousInput,
                                      const TransitionDef &transition, double progress,
                                      const QSize &canvas)
{
    const double p = std::clamp(progress, 0.0, 1.0);
    const QImage current = normalized(currentInput, canvas);
    const QImage previous = previousInput.isNull() ? canvasLike(canvas, Qt::transparent)
                                                    : normalized(previousInput, canvas);
    const QString &type = transition.type;

    if (type == QLatin1String("fadeIn")) {
        return overBlack(current, p);
    }
    if (type == QLatin1String("fadeOut")) {
        return overBlack(current, 1.0 - p);
    }
    if (type == QLatin1String("dipToBlack")) {
        if (p < 0.5) {
            return overBlack(previous, 1.0 - p * 2.0);
        }
        return overBlack(current, p * 2.0 - 1.0);
    }
    if (type == QLatin1String("dipToWhite")) {
        if (p < 0.5) {
            return overWhite(previous, 1.0 - p * 2.0);
        }
        return overWhite(current, p * 2.0 - 1.0);
    }
    if (type == QLatin1String("slideLeft") || type == QLatin1String("push")) {
        QImage result = canvasLike(canvas, Qt::black);
        QPainter painter(&result);
        painter.drawImage(QPointF(-p * canvas.width(), 0), previous);
        painter.drawImage(QPointF((1.0 - p) * canvas.width(), 0), current);
        return result;
    }
    if (type == QLatin1String("slideRight")) {
        QImage result = canvasLike(canvas, Qt::black);
        QPainter painter(&result);
        painter.drawImage(QPointF(p * canvas.width(), 0), previous);
        painter.drawImage(QPointF(-(1.0 - p) * canvas.width(), 0), current);
        return result;
    }
    if (type == QLatin1String("slideUp") || type == QLatin1String("slideDown")) {
        QImage result = canvasLike(canvas, Qt::black);
        QPainter painter(&result);
        const double direction = type == QLatin1String("slideUp") ? -1.0 : 1.0;
        painter.drawImage(QPointF(0, direction * p * canvas.height()), previous);
        painter.drawImage(QPointF(0, -direction * (1.0 - p) * canvas.height()), current);
        return result;
    }
    if (type == QLatin1String("iris")) {
        QImage result = previous.isNull() ? canvasLike(canvas, Qt::black) : previous;
        const double radius = std::hypot(canvas.width(), canvas.height()) * 0.5 * p;
        QPainter painter(&result);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath clip;
        clip.addEllipse(QPointF(canvas.width() * 0.5, canvas.height() * 0.5), radius, radius);
        painter.setClipPath(clip);
        painter.drawImage(0, 0, current);
        return result;
    }
    if (type == QLatin1String("diagonalWipe")) {
        QImage result = previous.isNull() ? canvasLike(canvas, Qt::black) : previous;
        const double edge = (canvas.width() + canvas.height()) * p;
        QPainterPath clip;
        clip.moveTo(0, 0);
        clip.lineTo(std::min<double>(canvas.width(), edge), 0);
        if (edge > canvas.width()) {
            clip.lineTo(edge - canvas.width(), canvas.height());
            clip.lineTo(0, canvas.height());
        }
        clip.closeSubpath();
        QPainter painter(&result);
        painter.setClipPath(clip);
        painter.drawImage(0, 0, current);
        return result;
    }
    if (type.startsWith(QLatin1String("wipe"))) {
        QImage result = previous.isNull() ? canvasLike(canvas, Qt::black) : previous;
        QRect reveal;
        if (type == QLatin1String("wipeLeft")) {
            reveal = QRect(static_cast<int>(canvas.width() * (1.0 - p)), 0,
                           static_cast<int>(canvas.width() * p), canvas.height());
        } else if (type == QLatin1String("wipeRight")) {
            reveal = QRect(0, 0, static_cast<int>(canvas.width() * p), canvas.height());
        } else if (type == QLatin1String("wipeUp")) {
            reveal = QRect(0, static_cast<int>(canvas.height() * (1.0 - p)), canvas.width(),
                           static_cast<int>(canvas.height() * p));
        } else {
            reveal = QRect(0, 0, canvas.width(), static_cast<int>(canvas.height() * p));
        }
        QPainter painter(&result);
        painter.setClipRect(reveal);
        painter.drawImage(0, 0, current);
        return result;
    }
    if (type == QLatin1String("zoomIn") || type == QLatin1String("zoomOut")) {
        const double outgoing = type == QLatin1String("zoomIn") ? 1.0 + 0.35 * p : 1.0 - 0.25 * p;
        const double incoming = type == QLatin1String("zoomIn") ? 0.7 + 0.3 * p : 1.25 - 0.25 * p;
        QImage result = canvasLike(canvas, Qt::black);
        QPainter painter(&result);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.setOpacity(1.0 - p * 0.35);
        const QImage outImage = scaled(previous, outgoing, 1.0);
        painter.drawImage(0, 0, outImage);
        painter.setOpacity(p);
        const QImage inImage = scaled(current, incoming, 1.0);
        painter.drawImage(0, 0, inImage);
        return result;
    }
    if (type == QLatin1String("blurTransition")) {
        const double radius = 18.0 * std::sin(M_PI * p);
        const QImage blurredPrevious = EffectProcessor::blur(previous, radius);
        const QImage blurredCurrent = EffectProcessor::blur(current, radius);
        return blend(blurredPrevious, blurredCurrent, p);
    }
    if (type == QLatin1String("flashTransition")) {
        QImage result = blend(previous, current, p);
        const double flash = std::sin(M_PI * p);
        QPainter painter(&result);
        painter.setOpacity(std::clamp(flash * 0.85, 0.0, 1.0));
        painter.fillRect(result.rect(), Qt::white);
        return result;
    }
    // Cross dissolve is the default and the fallback for unknown identifiers.
    return blend(previous.isNull() ? canvasLike(canvas, Qt::black) : previous, current, p);
}

QImage TransitionProcessor::compositeOutgoing(const QImage &outgoingInput,
                                              const QImage &incomingInput,
                                              const TransitionDef &transition, double progress,
                                              const QSize &canvas)
{
    const double p = std::clamp(progress, 0.0, 1.0);
    const QImage outgoing = normalized(outgoingInput, canvas);
    const QImage incoming =
        incomingInput.isNull() ? canvasLike(canvas, Qt::black) : normalized(incomingInput, canvas);
    if (transition.type == QLatin1String("fadeOut")
        || transition.type == QLatin1String("fadeIn")) {
        // Both fade identifiers describe the outgoing picture leaving towards
        // black when authored on the out side.
        TransitionDef fade = transition;
        fade.type = QStringLiteral("fadeOut");
        return composite(outgoing, QImage(), fade, p, canvas);
    }
    return composite(incoming, outgoing, transition, p, canvas);
}

} // namespace Veyra
