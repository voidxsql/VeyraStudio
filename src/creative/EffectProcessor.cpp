#include "EffectProcessor.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace Veyra {
namespace {

inline double clamp01(double value)
{
    return std::clamp(value, 0.0, 1.0);
}

inline int channel(double value)
{
    return std::clamp(static_cast<int>(std::lround(value)), 0, 255);
}

QImage toArgb(const QImage &image)
{
    if (image.isNull()) {
        return {};
    }
    if (image.format() == QImage::Format_ARGB32) {
        return image;
    }
    return image.convertToFormat(QImage::Format_ARGB32);
}

inline QRgb pixelAt(const QImage &image, int x, int y)
{
    x = std::clamp(x, 0, image.width() - 1);
    y = std::clamp(y, 0, image.height() - 1);
    return reinterpret_cast<const QRgb *>(image.constScanLine(y))[x];
}

QRgb sampleBilinear(const QImage &image, double x, double y)
{
    if (image.isNull()) {
        return qRgba(0, 0, 0, 0);
    }
    x = std::clamp(x, 0.0, image.width() - 1.0);
    y = std::clamp(y, 0.0, image.height() - 1.0);
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const int x1 = std::min(x0 + 1, image.width() - 1);
    const int y1 = std::min(y0 + 1, image.height() - 1);
    const double fx = x - x0;
    const double fy = y - y0;
    const QRgb p00 = pixelAt(image, x0, y0);
    const QRgb p10 = pixelAt(image, x1, y0);
    const QRgb p01 = pixelAt(image, x0, y1);
    const QRgb p11 = pixelAt(image, x1, y1);
    const auto channelAt = [](QRgb p, int shift) {
        return static_cast<double>((p >> shift) & 0xFF);
    };
    const auto mix = [&](int shift) {
        const double top = channelAt(p00, shift) * (1.0 - fx) + channelAt(p10, shift) * fx;
        const double bottom = channelAt(p01, shift) * (1.0 - fx) + channelAt(p11, shift) * fx;
        return top * (1.0 - fy) + bottom * fy;
    };
    return qRgba(channel(mix(16)), channel(mix(8)), channel(mix(0)),
                 channel(qAlpha(p00) * (1.0 - fx) * (1.0 - fy)
                         + qAlpha(p10) * fx * (1.0 - fy) + qAlpha(p01) * (1.0 - fx) * fy
                         + qAlpha(p11) * fx * fy));
}

QImage boxBlurHorizontal(const QImage &source, int radius)
{
    if (radius <= 0) {
        return source;
    }
    const int width = source.width();
    const int height = source.height();
    QImage result(source.size(), QImage::Format_ARGB32);
    std::vector<int> sumR(static_cast<size_t>(width + 1));
    std::vector<int> sumG(static_cast<size_t>(width + 1));
    std::vector<int> sumB(static_cast<size_t>(width + 1));
    std::vector<int> sumA(static_cast<size_t>(width + 1));
    for (int y = 0; y < height; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        sumR[0] = sumG[0] = sumB[0] = sumA[0] = 0;
        for (int x = 0; x < width; ++x) {
            sumR[static_cast<size_t>(x + 1)] = sumR[static_cast<size_t>(x)] + qRed(row[x]);
            sumG[static_cast<size_t>(x + 1)] = sumG[static_cast<size_t>(x)] + qGreen(row[x]);
            sumB[static_cast<size_t>(x + 1)] = sumB[static_cast<size_t>(x)] + qBlue(row[x]);
            sumA[static_cast<size_t>(x + 1)] = sumA[static_cast<size_t>(x)] + qAlpha(row[x]);
        }
        for (int x = 0; x < width; ++x) {
            const int left = std::max(0, x - radius);
            const int right = std::min(width - 1, x + radius);
            const int count = right - left + 1;
            const int inv = 1;
            out[x] = qRgba((sumR[static_cast<size_t>(right + 1)]
                            - sumR[static_cast<size_t>(left)]) * inv / count,
                           (sumG[static_cast<size_t>(right + 1)]
                            - sumG[static_cast<size_t>(left)]) * inv / count,
                           (sumB[static_cast<size_t>(right + 1)]
                            - sumB[static_cast<size_t>(left)]) * inv / count,
                           (sumA[static_cast<size_t>(right + 1)]
                            - sumA[static_cast<size_t>(left)]) * inv / count);
        }
    }
    return result;
}

QImage boxBlurVertical(const QImage &source, int radius)
{
    if (radius <= 0) {
        return source;
    }
    const int width = source.width();
    const int height = source.height();
    QImage result(source.size(), QImage::Format_ARGB32);
    for (int x = 0; x < width; ++x) {
        long long sumR = 0;
        long long sumG = 0;
        long long sumB = 0;
        long long sumA = 0;
        // Prime the window.
        for (int y = -radius; y <= radius; ++y) {
            const QRgb p = pixelAt(source, x, y);
            sumR += qRed(p);
            sumG += qGreen(p);
            sumB += qBlue(p);
            sumA += qAlpha(p);
        }
        for (int y = 0; y < height; ++y) {
            const int top = std::max(0, y - radius);
            const int bottom = std::min(height - 1, y + radius);
            const int count = bottom - top + 1;
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            out[x] = qRgba(static_cast<int>(sumR / count), static_cast<int>(sumG / count),
                           static_cast<int>(sumB / count), static_cast<int>(sumA / count));
            // Slide the window: remove the pixel that leaves, add the one that
            // enters. Clamp at the edges by re-reading the clamped pixel.
            const QRgb leaving = pixelAt(source, x, y - radius);
            const QRgb entering = pixelAt(source, x, y + radius + 1);
            sumR += qRed(entering) - qRed(leaving);
            sumG += qGreen(entering) - qGreen(leaving);
            sumB += qBlue(entering) - qBlue(leaving);
            sumA += qAlpha(entering) - qAlpha(leaving);
        }
    }
    return result;
}

QImage boxBlur(const QImage &source, int radius)
{
    if (radius <= 0) {
        return source;
    }
    return boxBlurVertical(boxBlurHorizontal(source, radius), radius);
}

QImage gaussianBlur(const QImage &source, double radius)
{
    if (radius <= 0.5) {
        return source;
    }
    // Three box passes approximate a Gaussian closely and stay linear in pixels.
    const int boxRadius = std::max(1, static_cast<int>(std::lround(radius / 1.5)));
    QImage result = source;
    for (int i = 0; i < 3; ++i) {
        result = boxBlur(result, boxRadius);
    }
    return result;
}

QImage directionalBlur(const QImage &source, double distance, double angle, int taps = 16)
{
    if (distance <= 0.5) {
        return source;
    }
    taps = std::clamp(taps, 2, 64);
    const double radians = qDegreesToRadians(angle);
    const double dx = std::cos(radians) * distance;
    const double dy = std::sin(radians) * distance;
    QImage result(source.size(), QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y) {
        QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            double r = 0.0;
            double g = 0.0;
            double b = 0.0;
            double a = 0.0;
            for (int i = 0; i < taps; ++i) {
                const double t = static_cast<double>(i) / (taps - 1) - 0.5;
                const QRgb p = sampleBilinear(source, x + dx * t, y + dy * t);
                r += qRed(p);
                g += qGreen(p);
                b += qBlue(p);
                a += qAlpha(p);
            }
            out[x] = qRgba(channel(r / taps), channel(g / taps), channel(b / taps),
                           channel(a / taps));
        }
    }
    return result;
}

QImage zoomBlur(const QImage &source, double strength, const QPointF &center)
{
    if (strength <= 0.5) {
        return source;
    }
    const int taps = 16;
    const double cx = center.x() * source.width();
    const double cy = center.y() * source.height();
    const double amount = std::clamp(strength / 100.0, 0.0, 0.9);
    QImage result(source.size(), QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y) {
        QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            double r = 0.0;
            double g = 0.0;
            double b = 0.0;
            double a = 0.0;
            for (int i = 0; i < taps; ++i) {
                const double scale = 1.0 - amount * static_cast<double>(i) / (taps - 1);
                const QRgb p = sampleBilinear(source, cx + (x - cx) * scale,
                                              cy + (y - cy) * scale);
                r += qRed(p);
                g += qGreen(p);
                b += qBlue(p);
                a += qAlpha(p);
            }
            out[x] = qRgba(channel(r / taps), channel(g / taps), channel(b / taps),
                           channel(a / taps));
        }
    }
    return result;
}

QImage radialBlur(const QImage &source, double strength)
{
    if (strength <= 0.5) {
        return source;
    }
    const int taps = 12;
    const double amount = std::clamp(strength / 200.0, 0.0, 0.5);
    const double cx = source.width() * 0.5;
    const double cy = source.height() * 0.5;
    const double maxRadius = std::hypot(cx, cy);
    QImage result(source.size(), QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y) {
        QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            const double radius = std::hypot(x - cx, y - cy);
            const double weight = amount * radius / maxRadius;
            double r = 0.0;
            double g = 0.0;
            double b = 0.0;
            double a = 0.0;
            for (int i = 0; i < taps; ++i) {
                const double scale = 1.0 - weight * static_cast<double>(i) / (taps - 1);
                const QRgb p = sampleBilinear(source, cx + (x - cx) * scale,
                                              cy + (y - cy) * scale);
                r += qRed(p);
                g += qGreen(p);
                b += qBlue(p);
                a += qAlpha(p);
            }
            out[x] = qRgba(channel(r / taps), channel(g / taps), channel(b / taps),
                           channel(a / taps));
        }
    }
    return result;
}

QImage sharpen(const QImage &source, double amount)
{
    if (amount <= 0.0) {
        return source;
    }
    QImage result(source.size(), QImage::Format_ARGB32);
    const double kernel[9] = {0.0, -amount, 0.0, -amount, 1.0 + 4.0 * amount, -amount,
                              0.0, -amount, 0.0};
    for (int y = 0; y < source.height(); ++y) {
        QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            double r = 0.0;
            double g = 0.0;
            double b = 0.0;
            double a = 0.0;
            for (int ky = -1; ky <= 1; ++ky) {
                for (int kx = -1; kx <= 1; ++kx) {
                    const QRgb p = pixelAt(source, x + kx, y + ky);
                    const double weight = kernel[(ky + 1) * 3 + (kx + 1)];
                    r += qRed(p) * weight;
                    g += qGreen(p) * weight;
                    b += qBlue(p) * weight;
                    a += qAlpha(p) * weight;
                }
            }
            out[x] = qRgba(channel(r), channel(g), channel(b), channel(a));
        }
    }
    return result;
}

QImage remap(const QImage &source, const std::function<QPointF(double, double)> &mapping)
{
    QImage result(source.size(), QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y) {
        QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            const QPointF sourcePoint = mapping(x, y);
            out[x] = sampleBilinear(source, sourcePoint.x(), sourcePoint.y());
        }
    }
    return result;
}

inline double luminance(double r, double g, double b)
{
    return 0.299 * r + 0.587 * g + 0.114 * b;
}

void rgbToHsv(double r, double g, double b, double &h, double &s, double &v)
{
    r /= 255.0;
    g /= 255.0;
    b /= 255.0;
    const double maxValue = std::max({r, g, b});
    const double minValue = std::min({r, g, b});
    const double delta = maxValue - minValue;
    v = maxValue;
    s = maxValue <= 0.0 ? 0.0 : delta / maxValue;
    if (delta <= 0.0) {
        h = 0.0;
    } else if (maxValue == r) {
        h = std::fmod((g - b) / delta, 6.0);
    } else if (maxValue == g) {
        h = (b - r) / delta + 2.0;
    } else {
        h = (r - g) / delta + 4.0;
    }
    h *= 60.0;
    if (h < 0.0) {
        h += 360.0;
    }
}

void hsvToRgb(double h, double s, double v, double &r, double &g, double &b)
{
    const double c = v * s;
    const double x = c * (1.0 - std::abs(std::fmod(h / 60.0, 2.0) - 1.0));
    const double m = v - c;
    double rr = 0.0;
    double gg = 0.0;
    double bb = 0.0;
    if (h < 60.0) {
        rr = c;
        gg = x;
    } else if (h < 120.0) {
        rr = x;
        gg = c;
    } else if (h < 180.0) {
        gg = c;
        bb = x;
    } else if (h < 240.0) {
        gg = x;
        bb = c;
    } else if (h < 300.0) {
        rr = x;
        bb = c;
    } else {
        rr = c;
        bb = x;
    }
    r = (rr + m) * 255.0;
    g = (gg + m) * 255.0;
    b = (bb + m) * 255.0;
}

inline double hashUnit(int x, int y, int seed, int frame)
{
    quint32 value = static_cast<quint32>(x) * 374761393u + static_cast<quint32>(y) * 668265263u
                    + static_cast<quint32>(seed) * 2246822519u
                    + static_cast<quint32>(frame) * 3266489917u;
    value = (value ^ (value >> 13)) * 1274126177u;
    value ^= value >> 16;
    return static_cast<double>(value & 0x00FFFFFFu) / static_cast<double>(0x00FFFFFFu);
}

QImage applyColorEffect(const QImage &source, const QString &id, const EffectInstance &effect)
{
    QImage result = source.copy();
    const int width = result.width();
    const int height = result.height();
    const double brightness = effect.number(QStringLiteral("amount"));
    for (int y = 0; y < height; ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const QRgb p = row[x];
            double r = qRed(p);
            double g = qGreen(p);
            double b = qBlue(p);
            const int alpha = qAlpha(p);

            if (id == QLatin1String("brightness")) {
                const double offset = brightness * 255.0;
                r += offset;
                g += offset;
                b += offset;
            } else if (id == QLatin1String("contrast")) {
                const double factor = 1.0 + brightness;
                r = (r - 128.0) * factor + 128.0;
                g = (g - 128.0) * factor + 128.0;
                b = (b - 128.0) * factor + 128.0;
            } else if (id == QLatin1String("saturation")) {
                const double amount = effect.number(QStringLiteral("amount"), 1.0);
                const double luma = luminance(r, g, b);
                r = luma + (r - luma) * amount;
                g = luma + (g - luma) * amount;
                b = luma + (b - luma) * amount;
            } else if (id == QLatin1String("exposure")) {
                const double factor =
                    std::pow(2.0, effect.number(QStringLiteral("stops")));
                r *= factor;
                g *= factor;
                b *= factor;
            } else if (id == QLatin1String("gamma")) {
                const double gamma =
                    std::max(0.01, effect.number(QStringLiteral("value"), 1.0));
                r = 255.0 * std::pow(std::clamp(r / 255.0, 0.0, 1.0), 1.0 / gamma);
                g = 255.0 * std::pow(std::clamp(g / 255.0, 0.0, 1.0), 1.0 / gamma);
                b = 255.0 * std::pow(std::clamp(b / 255.0, 0.0, 1.0), 1.0 / gamma);
            } else if (id == QLatin1String("temperature")) {
                const double amount = effect.number(QStringLiteral("amount"));
                r += amount * 45.0;
                b -= amount * 45.0;
            } else if (id == QLatin1String("tint")) {
                const double amount = effect.number(QStringLiteral("amount"));
                g -= amount * 45.0;
                r += amount * 18.0;
                b += amount * 18.0;
            } else if (id == QLatin1String("highlights")) {
                const double amount = effect.number(QStringLiteral("amount"));
                const double luma = luminance(r, g, b) / 255.0;
                if (luma > 0.5) {
                    const double weight = (luma - 0.5) * 2.0 * amount * 255.0;
                    r += weight;
                    g += weight;
                    b += weight;
                }
            } else if (id == QLatin1String("shadows")) {
                const double amount = effect.number(QStringLiteral("amount"));
                const double luma = luminance(r, g, b) / 255.0;
                if (luma < 0.5) {
                    const double weight = (0.5 - luma) * 2.0 * amount * 255.0;
                    r += weight;
                    g += weight;
                    b += weight;
                }
            } else if (id == QLatin1String("vibrance")) {
                const double amount = effect.number(QStringLiteral("amount"));
                const double luma = luminance(r, g, b);
                const double maxValue = std::max({r, g, b});
                const double minValue = std::min({r, g, b});
                const double sat = maxValue <= 0.0 ? 0.0 : (maxValue - minValue) / maxValue;
                const double weight = amount * (1.0 - sat) * 2.0;
                r = luma + (r - luma) * (1.0 + weight);
                g = luma + (g - luma) * (1.0 + weight);
                b = luma + (b - luma) * (1.0 + weight);
            } else if (id == QLatin1String("hue")) {
                double h = 0.0;
                double s = 0.0;
                double v = 0.0;
                rgbToHsv(r, g, b, h, s, v);
                h = std::fmod(h + effect.number(QStringLiteral("degrees")) + 360.0, 360.0);
                hsvToRgb(h, s, v, r, g, b);
            } else if (id == QLatin1String("colorBalance")) {
                r += effect.number(QStringLiteral("red")) * 90.0;
                g += effect.number(QStringLiteral("green")) * 90.0;
                b += effect.number(QStringLiteral("blue")) * 90.0;
            } else if (id == QLatin1String("rgb")) {
                r *= effect.number(QStringLiteral("red"), 1.0);
                g *= effect.number(QStringLiteral("green"), 1.0);
                b *= effect.number(QStringLiteral("blue"), 1.0);
            } else if (id == QLatin1String("whiteBalance")) {
                const double temperature = effect.number(QStringLiteral("temperature"));
                const double tint = effect.number(QStringLiteral("tint"));
                r += temperature * 40.0 + tint * 12.0;
                b -= temperature * 40.0 + tint * 12.0;
                g -= tint * 35.0;
            } else if (id == QLatin1String("fade")) {
                const double amount = effect.number(QStringLiteral("amount"));
                r = r * (1.0 - 0.45 * amount) + 55.0 * amount;
                g = g * (1.0 - 0.45 * amount) + 55.0 * amount;
                b = b * (1.0 - 0.45 * amount) + 55.0 * amount;
            } else if (id == QLatin1String("blackLevel")) {
                const double amount = std::clamp(effect.number(QStringLiteral("amount")), 0.0,
                                                 0.49);
                const double scale = 1.0 / (1.0 - amount);
                r = (r / 255.0 - amount) * scale * 255.0;
                g = (g / 255.0 - amount) * scale * 255.0;
                b = (b / 255.0 - amount) * scale * 255.0;
            } else if (id == QLatin1String("whiteLevel")) {
                const double amount =
                    std::clamp(effect.number(QStringLiteral("amount"), 1.0), 0.2, 1.0);
                r = r / amount;
                g = g / amount;
                b = b / amount;
            } else if (id == QLatin1String("grayscale")) {
                const double amount = clamp01(effect.number(QStringLiteral("amount"), 1.0));
                const double luma = luminance(r, g, b);
                r = r * (1.0 - amount) + luma * amount;
                g = g * (1.0 - amount) + luma * amount;
                b = b * (1.0 - amount) + luma * amount;
            } else if (id == QLatin1String("sepia")) {
                const double amount = clamp01(effect.number(QStringLiteral("amount"), 1.0));
                const double sepiaR = 0.393 * r + 0.769 * g + 0.189 * b;
                const double sepiaG = 0.349 * r + 0.686 * g + 0.168 * b;
                const double sepiaB = 0.272 * r + 0.534 * g + 0.131 * b;
                r = r * (1.0 - amount) + sepiaR * amount;
                g = g * (1.0 - amount) + sepiaG * amount;
                b = b * (1.0 - amount) + sepiaB * amount;
            } else if (id == QLatin1String("threshold")) {
                const double level = clamp01(effect.number(QStringLiteral("level"), 0.5))
                                     * 255.0;
                const double value = luminance(r, g, b) >= level ? 255.0 : 0.0;
                r = value;
                g = value;
                b = value;
            } else if (id == QLatin1String("duotone")) {
                const double amount = clamp01(effect.number(QStringLiteral("amount"), 1.0));
                const QColor shadow =
                    effect.color(QStringLiteral("shadow"), QColor(27, 16, 53));
                const QColor highlight =
                    effect.color(QStringLiteral("highlight"), QColor(255, 184, 107));
                const double t = clamp01(luminance(r, g, b) / 255.0);
                const double duoR = shadow.red() * (1.0 - t) + highlight.red() * t;
                const double duoG = shadow.green() * (1.0 - t) + highlight.green() * t;
                const double duoB = shadow.blue() * (1.0 - t) + highlight.blue() * t;
                r = r * (1.0 - amount) + duoR * amount;
                g = g * (1.0 - amount) + duoG * amount;
                b = b * (1.0 - amount) + duoB * amount;
            }

            row[x] = qRgba(channel(r), channel(g), channel(b), alpha);
        }
    }
    return result;
}

QImage applyBlurEffect(const QImage &source, const QString &id, const EffectInstance &effect)
{
    if (id == QLatin1String("gaussianBlur")) {
        return gaussianBlur(source, effect.number(QStringLiteral("radius")));
    }
    if (id == QLatin1String("boxBlur")) {
        return boxBlur(source, static_cast<int>(effect.number(QStringLiteral("radius"))));
    }
    if (id == QLatin1String("directionalBlur")) {
        return directionalBlur(source, effect.number(QStringLiteral("distance")),
                               effect.number(QStringLiteral("angle")));
    }
    if (id == QLatin1String("motionBlur")) {
        return directionalBlur(source, effect.number(QStringLiteral("distance")),
                               effect.number(QStringLiteral("angle")), 24);
    }
    if (id == QLatin1String("zoomBlur")) {
        return zoomBlur(source, effect.number(QStringLiteral("strength")),
                        effect.point(QStringLiteral("center"), QPointF(0.5, 0.5)));
    }
    if (id == QLatin1String("radialBlur")) {
        return radialBlur(source, effect.number(QStringLiteral("strength")));
    }
    if (id == QLatin1String("sharpen")) {
        return sharpen(source, effect.number(QStringLiteral("amount")));
    }
    if (id == QLatin1String("softFocus")) {
        const QImage soft = gaussianBlur(source, effect.number(QStringLiteral("radius")));
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        QImage result(source.size(), QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); ++y) {
            const QRgb *sharpRow = reinterpret_cast<const QRgb *>(source.constScanLine(y));
            const QRgb *softRow = reinterpret_cast<const QRgb *>(soft.constScanLine(y));
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                const QRgb a = sharpRow[x];
                const QRgb b = softRow[x];
                out[x] = qRgba(channel(qRed(a) * (1.0 - amount) + qRed(b) * amount),
                               channel(qGreen(a) * (1.0 - amount) + qGreen(b) * amount),
                               channel(qBlue(a) * (1.0 - amount) + qBlue(b) * amount),
                               qAlpha(a));
            }
        }
        return result;
    }
    return source;
}

QImage applyDistortionEffect(const QImage &source, const QString &id,
                             const EffectInstance &effect, double localFrame)
{
    if (id == QLatin1String("mirror")) {
        const int mode = static_cast<int>(effect.number(QStringLiteral("mode"), 0.0));
        QImage result(source.size(), QImage::Format_ARGB32);
        const int halfWidth = source.width() / 2;
        const int halfHeight = source.height() / 2;
        for (int y = 0; y < source.height(); ++y) {
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                int sx = x;
                int sy = y;
                if ((mode == 0 || mode == 2) && x >= halfWidth) {
                    sx = std::max(0, source.width() - 1 - x);
                }
                if ((mode == 1 || mode == 2) && y >= halfHeight) {
                    sy = std::max(0, source.height() - 1 - y);
                }
                out[x] = pixelAt(source, sx, sy);
            }
        }
        return result;
    }
    if (id == QLatin1String("swirl")) {
        const double strength = effect.number(QStringLiteral("strength"), 90.0) * M_PI / 180.0;
        const double radius = std::max(
            1.0, effect.number(QStringLiteral("radius"), 0.5)
                     * std::min(source.width(), source.height()) * 0.5);
        const double cx = source.width() * 0.5;
        const double cy = source.height() * 0.5;
        return remap(source, [cx, cy, radius, strength](double x, double y) {
            const double dx = x - cx;
            const double dy = y - cy;
            const double distance = std::hypot(dx, dy);
            if (distance >= radius) {
                return QPointF(x, y);
            }
            const double falloff = 1.0 - distance / radius;
            const double angle = strength * falloff * falloff;
            const double cs = std::cos(angle);
            const double sn = std::sin(angle);
            return QPointF(cx + dx * cs - dy * sn, cy + dx * sn + dy * cs);
        });
    }
    if (id == QLatin1String("chromaticAberration")) {
        const double amount = effect.number(QStringLiteral("amount"));
        QImage result(source.size(), QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); ++y) {
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                const QRgb red = sampleBilinear(source, x + amount, y);
                const QRgb green = pixelAt(source, x, y);
                const QRgb blue = sampleBilinear(source, x - amount, y);
                out[x] = qRgba(qRed(red), qGreen(green), qBlue(blue), qAlpha(green));
            }
        }
        return result;
    }
    if (id == QLatin1String("rgbSplit")) {
        const double radians = qDegreesToRadians(effect.number(QStringLiteral("angle")));
        const double distance = effect.number(QStringLiteral("distance"));
        const double dx = std::cos(radians) * distance;
        const double dy = std::sin(radians) * distance;
        QImage result(source.size(), QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); ++y) {
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                const QRgb red = sampleBilinear(source, x + dx, y + dy);
                const QRgb green = pixelAt(source, x, y);
                const QRgb blue = sampleBilinear(source, x - dx, y - dy);
                out[x] = qRgba(qRed(red), qGreen(green), qBlue(blue), qAlpha(green));
            }
        }
        return result;
    }
    if (id == QLatin1String("rgbDisplacement")) {
        const double amount = effect.number(QStringLiteral("amount"));
        const int seed = static_cast<int>(effect.number(QStringLiteral("seed"), 1));
        QImage result(source.size(), QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); ++y) {
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                const double ox = (hashUnit(x / 8, y / 8, seed, 0) - 0.5) * amount;
                const double oy = (hashUnit(x / 8, y / 8, seed + 1, 0) - 0.5) * amount;
                const QRgb red = sampleBilinear(source, x + ox, y + oy);
                const QRgb green = pixelAt(source, x, y);
                const QRgb blue = sampleBilinear(source, x - ox, y - oy);
                out[x] = qRgba(qRed(red), qGreen(green), qBlue(blue), qAlpha(green));
            }
        }
        return result;
    }
    if (id == QLatin1String("digitalGlitch")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        const int seed = static_cast<int>(effect.number(QStringLiteral("seed"), 7));
        const int frame = static_cast<int>(std::floor(localFrame));
        QImage result(source.size(), QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); ++y) {
            const int block = y / 12;
            const double shift =
                (hashUnit(block, 0, seed, frame / 2) - 0.5) * amount * source.width() * 0.25;
            QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                int sourceX = static_cast<int>(std::lround(x + shift));
                if (hashUnit(x / 24, y / 24, seed + 3, frame / 3) < amount * 0.08) {
                    sourceX += static_cast<int>((hashUnit(x, y, seed, frame) - 0.5) * 40.0);
                }
                out[x] = pixelAt(source, sourceX, y);
            }
        }
        return result;
    }
    if (id == QLatin1String("horizontalDisplacement")) {
        const double amount = effect.number(QStringLiteral("amount"));
        const int frame = static_cast<int>(std::floor(localFrame));
        return remap(source, [amount, frame](double x, double y) {
            const double shift = std::sin(y * 0.08 + frame * 0.5) * amount;
            return QPointF(x + shift, y);
        });
    }
    if (id == QLatin1String("pixelate")) {
        const int size = std::max(1, static_cast<int>(effect.number(QStringLiteral("size"), 8)));
        QImage result(source.size(), QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); y += size) {
            for (int x = 0; x < source.width(); x += size) {
                long long r = 0;
                long long g = 0;
                long long b = 0;
                long long a = 0;
                int count = 0;
                for (int by = y; by < std::min(y + size, source.height()); ++by) {
                    for (int bx = x; bx < std::min(x + size, source.width()); ++bx) {
                        const QRgb p = pixelAt(source, bx, by);
                        r += qRed(p);
                        g += qGreen(p);
                        b += qBlue(p);
                        a += qAlpha(p);
                        ++count;
                    }
                }
                if (count == 0) {
                    continue;
                }
                const QRgb block = qRgba(static_cast<int>(r / count), static_cast<int>(g / count),
                                         static_cast<int>(b / count),
                                         static_cast<int>(a / count));
                for (int by = y; by < std::min(y + size, source.height()); ++by) {
                    QRgb *out = reinterpret_cast<QRgb *>(result.scanLine(by));
                    for (int bx = x; bx < std::min(x + size, source.width()); ++bx) {
                        out[bx] = block;
                    }
                }
            }
        }
        return result;
    }
    if (id == QLatin1String("wave")) {
        const double amplitude = effect.number(QStringLiteral("amplitude"));
        const double frequency = effect.number(QStringLiteral("frequency"), 3.0);
        const double phase = qDegreesToRadians(effect.number(QStringLiteral("phase")));
        const int frame = static_cast<int>(std::floor(localFrame));
        return remap(source, [amplitude, frequency, phase, frame](double x, double y) {
            const double wave = std::sin(y / std::max(1.0, amplitude) * frequency + phase
                                         + frame * 0.2);
            return QPointF(x + wave * amplitude, y + std::cos(x / 40.0 + phase) * amplitude * 0.3);
        });
    }
    if (id == QLatin1String("lensDistortion")) {
        const double amount = effect.number(QStringLiteral("amount"));
        const double cx = source.width() * 0.5;
        const double cy = source.height() * 0.5;
        const double maxRadius = std::hypot(cx, cy);
        return remap(source, [amount, cx, cy, maxRadius](double x, double y) {
            const double dx = (x - cx) / maxRadius;
            const double dy = (y - cy) / maxRadius;
            const double r2 = dx * dx + dy * dy;
            const double factor = 1.0 + amount * r2;
            return QPointF(cx + dx * factor * maxRadius, cy + dy * factor * maxRadius);
        });
    }
    if (id == QLatin1String("shake")) {
        const double amount = effect.number(QStringLiteral("amount"));
        const int seed = static_cast<int>(effect.number(QStringLiteral("seed"), 3));
        const int frame = static_cast<int>(std::floor(localFrame));
        const double ox = (hashUnit(0, 0, seed, frame) - 0.5) * amount;
        const double oy = (hashUnit(1, 0, seed, frame) - 0.5) * amount;
        return remap(source, [ox, oy](double x, double y) { return QPointF(x - ox, y - oy); });
    }
    return source;
}

QImage applyCinematicEffect(const QImage &source, const QString &id, const EffectInstance &effect,
                            double localFrame)
{
    QImage result = source.copy();
    const int frame = static_cast<int>(std::floor(localFrame));

    if (id == QLatin1String("vignette")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        const double softness = clamp01(effect.number(QStringLiteral("softness"), 0.5));
        const double cx = result.width() * 0.5;
        const double cy = result.height() * 0.5;
        const double maxRadius = std::hypot(cx, cy);
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const double radius = std::hypot(x - cx, y - cy) / maxRadius;
                const double edge = clamp01((radius - (0.6 - softness * 0.3))
                                            / std::max(0.001, softness));
                const double factor = 1.0 - amount * edge * edge;
                const QRgb p = row[x];
                row[x] = qRgba(channel(qRed(p) * factor), channel(qGreen(p) * factor),
                               channel(qBlue(p) * factor), qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("filmGrain") || id == QLatin1String("noise")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        const int seed = static_cast<int>(effect.number(QStringLiteral("seed"), 11));
        const bool monochrome = id == QLatin1String("noise");
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                const double noise = (hashUnit(x, y, seed, frame) - 0.5) * amount * 120.0;
                const double grainR = monochrome ? noise
                                                 : (hashUnit(x, y, seed, frame) - 0.5) * amount * 90.0;
                const double grainG = monochrome ? noise
                                                 : (hashUnit(x, y, seed + 1, frame) - 0.5)
                                                       * amount * 90.0;
                const double grainB = monochrome ? noise
                                                 : (hashUnit(x, y, seed + 2, frame) - 0.5)
                                                       * amount * 90.0;
                row[x] = qRgba(channel(qRed(p) + grainR), channel(qGreen(p) + grainG),
                               channel(qBlue(p) + grainB), qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("glow") || id == QLatin1String("bloom")) {
        const double threshold = clamp01(effect.number(QStringLiteral("threshold"), 0.6));
        const double intensity = effect.number(QStringLiteral("intensity"), 0.6);
        const double radius = effect.number(QStringLiteral("radius"), 16.0);
        QImage bright(source.size(), QImage::Format_ARGB32);
        bright.fill(Qt::transparent);
        for (int y = 0; y < source.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(source.constScanLine(y));
            QRgb *out = reinterpret_cast<QRgb *>(bright.scanLine(y));
            for (int x = 0; x < source.width(); ++x) {
                const QRgb p = row[x];
                const double luma = luminance(qRed(p), qGreen(p), qBlue(p)) / 255.0;
                if (luma <= threshold) {
                    continue;
                }
                const double weight = (luma - threshold) / std::max(0.001, 1.0 - threshold);
                out[x] = qRgba(qRed(p), qGreen(p), qBlue(p),
                               channel(qAlpha(p) * weight * 255.0));
            }
        }
        const QImage halo = gaussianBlur(bright, radius);
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            const QRgb *haloRow = reinterpret_cast<const QRgb *>(halo.constScanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                const QRgb h = haloRow[x];
                const double alpha = qAlpha(h) / 255.0;
                row[x] = qRgba(channel(qRed(p) + qRed(h) * alpha * intensity),
                               channel(qGreen(p) + qGreen(h) * alpha * intensity),
                               channel(qBlue(p) + qBlue(h) * alpha * intensity), qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("lightLeak")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        const QColor color = effect.color(QStringLiteral("color"), QColor(255, 140, 40));
        QImage overlay(result.size(), QImage::Format_ARGB32);
        overlay.fill(Qt::transparent);
        QPainter painter(&overlay);
        painter.setRenderHint(QPainter::Antialiasing);
        QRadialGradient gradient(QPointF(0, 0), std::hypot(result.width(), result.height()));
        QColor inner = color;
        inner.setAlphaF(amount);
        QColor outer = color;
        outer.setAlphaF(0.0);
        gradient.setColorAt(0.0, inner);
        gradient.setColorAt(1.0, outer);
        painter.fillRect(overlay.rect(), gradient);
        painter.end();
        QPainter blend(&result);
        blend.setCompositionMode(QPainter::CompositionMode_Screen);
        blend.drawImage(0, 0, overlay);
        return result;
    }
    if (id == QLatin1String("flash")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        const QColor color = effect.color(QStringLiteral("color"), Qt::white);
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                row[x] = qRgba(channel(qRed(p) * (1.0 - amount) + color.red() * amount),
                               channel(qGreen(p) * (1.0 - amount) + color.green() * amount),
                               channel(qBlue(p) * (1.0 - amount) + color.blue() * amount),
                               qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("vhs")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        QImage shifted = remap(source, [amount, frame](double x, double y) {
            const double wobble = std::sin(y * 0.05 + frame * 0.7) * amount * 6.0;
            return QPointF(x + wobble, y);
        });
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(shifted.scanLine(y));
            const double scan = (y % 3 == 0) ? 1.0 - 0.18 * amount : 1.0;
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                const QRgb bleedRed = sampleBilinear(source, x + 3.0 * amount, y);
                const double noise = (hashUnit(x, y, 23, frame) - 0.5) * amount * 30.0;
                row[x] = qRgba(channel((qRed(bleedRed) * 0.6 + qRed(p) * 0.4) * scan + noise),
                               channel(qGreen(p) * scan + noise),
                               channel(qBlue(p) * scan + noise), qAlpha(p));
            }
        }
        return shifted;
    }
    if (id == QLatin1String("retroFilm")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            const double cx = result.width() * 0.5;
            const double cy = result.height() * 0.5;
            const double maxRadius = std::hypot(cx, cy);
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                double r = qRed(p) * 1.08;
                double g = qGreen(p);
                double b = qBlue(p) * 0.92;
                r = r * (1.0 - 0.18 * amount) + 45.0 * amount;
                g = g * (1.0 - 0.18 * amount) + 40.0 * amount;
                b = b * (1.0 - 0.18 * amount) + 30.0 * amount;
                const double radius = std::hypot(x - cx, y - cy) / maxRadius;
                const double factor = 1.0 - amount * 0.35 * radius * radius;
                const double noise = (hashUnit(x, y, 31, frame) - 0.5) * amount * 22.0;
                row[x] = qRgba(channel((r + noise) * factor), channel((g + noise) * factor),
                               channel((b + noise) * factor), qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("filmDamage")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount")));
        const int seed = static_cast<int>(effect.number(QStringLiteral("seed"), 17));
        QImage damaged = remap(source, [amount, seed, frame](double x, double y) {
            const double shakeY = (hashUnit(0, 0, seed, frame) - 0.5) * amount * 4.0;
            return QPointF(x, y + shakeY);
        });
        QPainter painter(&damaged);
        painter.setRenderHint(QPainter::Antialiasing);
        const int scratches = static_cast<int>(amount * 8.0);
        for (int i = 0; i < scratches; ++i) {
            const double x = hashUnit(i, 0, seed, frame) * damaged.width();
            QColor color(255, 255, 255, static_cast<int>(amount * 70));
            painter.setPen(QPen(color, 1.0 + hashUnit(i, 1, seed, frame) * 2.0));
            painter.drawLine(QPointF(x, 0), QPointF(x + (hashUnit(i, 2, seed, frame) - 0.5) * 20,
                                                    damaged.height()));
        }
        const int dust = static_cast<int>(amount * 120.0);
        for (int i = 0; i < dust; ++i) {
            const double x = hashUnit(i, 10, seed, frame) * damaged.width();
            const double y = hashUnit(i, 11, seed, frame) * damaged.height();
            const double radius = 0.5 + hashUnit(i, 12, seed, frame) * amount * 3.0;
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, static_cast<int>(amount * 110)));
            painter.drawEllipse(QPointF(x, y), radius, radius);
        }
        painter.end();
        return damaged;
    }
    if (id == QLatin1String("invert")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount"), 1.0));
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                row[x] = qRgba(channel(qRed(p) * (1.0 - amount) + (255 - qRed(p)) * amount),
                               channel(qGreen(p) * (1.0 - amount) + (255 - qGreen(p)) * amount),
                               channel(qBlue(p) * (1.0 - amount) + (255 - qBlue(p)) * amount),
                               qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("posterize")) {
        const int levels = std::clamp(static_cast<int>(effect.number(QStringLiteral("levels"), 6)),
                                      2, 32);
        const double step = 255.0 / (levels - 1);
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                row[x] = qRgba(channel(std::round(qRed(p) / step) * step),
                               channel(std::round(qGreen(p) / step) * step),
                               channel(std::round(qBlue(p) / step) * step), qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("edgeDetect") || id == QLatin1String("outline")) {
        const double amount =
            clamp01(effect.number(QStringLiteral("amount"), 1.0));
        const int thickness = std::clamp(
            static_cast<int>(effect.number(QStringLiteral("thickness"), 1)), 1, 8);
        QImage edges(result.size(), QImage::Format_ARGB32);
        edges.fill(Qt::transparent);
        for (int y = 0; y < result.height(); ++y) {
            QRgb *out = reinterpret_cast<QRgb *>(edges.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const auto lumaAt = [&](int sx, int sy) {
                    const QRgb p = pixelAt(source, sx, sy);
                    return luminance(qRed(p), qGreen(p), qBlue(p));
                };
                const double gx = -lumaAt(x - 1, y - 1) - 2.0 * lumaAt(x - 1, y)
                                  - lumaAt(x - 1, y + 1) + lumaAt(x + 1, y - 1)
                                  + 2.0 * lumaAt(x + 1, y) + lumaAt(x + 1, y + 1);
                const double gy = -lumaAt(x - 1, y - 1) - 2.0 * lumaAt(x, y - 1)
                                  - lumaAt(x + 1, y - 1) + lumaAt(x - 1, y + 1)
                                  + 2.0 * lumaAt(x, y + 1) + lumaAt(x + 1, y + 1);
                const double magnitude = std::min(255.0, std::hypot(gx, gy));
                out[x] = qRgba(255, 255, 255, channel(magnitude));
            }
        }
        if (id == QLatin1String("edgeDetect")) {
            QImage output(result.size(), QImage::Format_ARGB32);
            for (int y = 0; y < result.height(); ++y) {
                QRgb *out = reinterpret_cast<QRgb *>(output.scanLine(y));
                const QRgb *edge = reinterpret_cast<const QRgb *>(edges.constScanLine(y));
                for (int x = 0; x < result.width(); ++x) {
                    const double value = qAlpha(edge[x]) * amount;
                    out[x] = qRgba(channel(value), channel(value), channel(value), 255);
                }
            }
            return output;
        }
        // Outline: dilate the edge map and overlay it.
        for (int y = 0; y < result.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                int maxAlpha = 0;
                for (int dy = -thickness; dy <= thickness; ++dy) {
                    for (int dx = -thickness; dx <= thickness; ++dx) {
                        maxAlpha = std::max(maxAlpha, qAlpha(pixelAt(edges, x + dx, y + dy)));
                    }
                }
                const QRgb p = row[x];
                const double mix = maxAlpha / 255.0 * amount;
                row[x] = qRgba(channel(qRed(p) * (1.0 - mix) + 255.0 * mix),
                               channel(qGreen(p) * (1.0 - mix) + 255.0 * mix),
                               channel(qBlue(p) * (1.0 - mix) + 255.0 * mix), qAlpha(p));
            }
        }
        return result;
    }
    if (id == QLatin1String("scanlines")) {
        const double amount = clamp01(effect.number(QStringLiteral("amount"), 0.35));
        const int spacing =
            std::max(2, static_cast<int>(effect.number(QStringLiteral("spacing"), 4.0)));
        for (int y = 0; y < result.height(); ++y) {
            if (y % spacing != 0) {
                continue;
            }
            QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x) {
                const QRgb p = row[x];
                const double factor = 1.0 - amount * 0.55;
                row[x] = qRgba(channel(qRed(p) * factor), channel(qGreen(p) * factor),
                               channel(qBlue(p) * factor), qAlpha(p));
            }
        }
        return result;
    }
    return result;
}

void multiplyAlpha(QImage &image, const QImage &mask, double opacity)
{
    for (int y = 0; y < image.height(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(image.scanLine(y));
        const QRgb *maskRow = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const double factor = (qAlpha(maskRow[x]) / 255.0) * clamp01(opacity);
            row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]),
                           channel(qAlpha(row[x]) * factor));
        }
    }
}

} // namespace

namespace {

/// Pixel-denominated effect parameters must follow the render scale, otherwise
/// a half-resolution preview would show a blur half as wide as the export.
EffectInstance scaledPixelParameters(const EffectInstance &effect, double pixelScale)
{
    if (pixelScale <= 0.0 || std::abs(pixelScale - 1.0) < 1e-6) {
        return effect;
    }
    const QString &id = effect.effectId;
    QStringList parameters;
    if (id == QLatin1String("gaussianBlur") || id == QLatin1String("boxBlur")
        || id == QLatin1String("softFocus") || id == QLatin1String("glow")
        || id == QLatin1String("bloom")) {
        parameters = {QStringLiteral("radius")};
    } else if (id == QLatin1String("directionalBlur") || id == QLatin1String("motionBlur")
               || id == QLatin1String("rgbSplit")) {
        parameters = {QStringLiteral("distance")};
    } else if (id == QLatin1String("chromaticAberration")
               || id == QLatin1String("rgbDisplacement")
               || id == QLatin1String("horizontalDisplacement")
               || id == QLatin1String("shake")) {
        parameters = {QStringLiteral("amount")};
    } else if (id == QLatin1String("pixelate")) {
        parameters = {QStringLiteral("size")};
    } else if (id == QLatin1String("wave")) {
        parameters = {QStringLiteral("amplitude")};
    } else {
        return effect;
    }
    EffectInstance scaled = effect;
    for (const QString &parameter : parameters) {
        if (scaled.parameters.contains(parameter)) {
            scaled.parameters[parameter] =
                scaled.parameters.value(parameter).toDouble() * pixelScale;
        }
    }
    return scaled;
}

} // namespace

QImage EffectProcessor::applyStack(const QImage &input, const QVector<EffectInstance> &effects,
                                   double localFrame, double pixelScale)
{
    QImage image = toArgb(input);
    for (const EffectInstance &effect : effects) {
        if (!effect.enabled) {
            continue;
        }
        image = applyEffect(image, effect, localFrame, pixelScale);
    }
    return image;
}

QImage EffectProcessor::applyEffect(const QImage &input, const EffectInstance &effect,
                                    double localFrame, double pixelScale)
{
    QImage image = toArgb(input);
    if (image.isNull() || !effect.enabled) {
        return image;
    }
    // Evaluate animated parameters into a copy so every effect implementation
    // sees a plain value.
    EffectInstance evaluated = effect;
    for (auto it = effect.animations.constBegin(); it != effect.animations.constEnd(); ++it) {
        if (it.value().animated) {
            evaluated.parameters.insert(it.key(), it.value().evaluate(localFrame));
        }
    }
    evaluated = scaledPixelParameters(evaluated, pixelScale);
    const QString &id = evaluated.effectId;

    static const QStringList colorEffects = {
        QStringLiteral("brightness"),   QStringLiteral("contrast"),
        QStringLiteral("saturation"),   QStringLiteral("exposure"),
        QStringLiteral("gamma"),        QStringLiteral("temperature"),
        QStringLiteral("tint"),         QStringLiteral("highlights"),
        QStringLiteral("shadows"),      QStringLiteral("vibrance"),
        QStringLiteral("hue"),          QStringLiteral("colorBalance"),
        QStringLiteral("rgb"),          QStringLiteral("whiteBalance"),
        QStringLiteral("fade"),         QStringLiteral("blackLevel"),
        QStringLiteral("whiteLevel"),   QStringLiteral("grayscale"),
        QStringLiteral("sepia"),        QStringLiteral("threshold"),
        QStringLiteral("duotone"),
    };
    static const QStringList blurEffects = {
        QStringLiteral("gaussianBlur"),     QStringLiteral("boxBlur"),
        QStringLiteral("directionalBlur"),  QStringLiteral("motionBlur"),
        QStringLiteral("zoomBlur"),         QStringLiteral("radialBlur"),
        QStringLiteral("sharpen"),          QStringLiteral("softFocus"),
    };
    static const QStringList distortionEffects = {
        QStringLiteral("chromaticAberration"), QStringLiteral("rgbSplit"),
        QStringLiteral("rgbDisplacement"),     QStringLiteral("digitalGlitch"),
        QStringLiteral("horizontalDisplacement"), QStringLiteral("pixelate"),
        QStringLiteral("wave"),                QStringLiteral("lensDistortion"),
        QStringLiteral("shake"),               QStringLiteral("mirror"),
        QStringLiteral("swirl"),
    };

    if (colorEffects.contains(id)) {
        return applyColorEffect(image, id, evaluated);
    }
    if (blurEffects.contains(id)) {
        return applyBlurEffect(image, id, evaluated);
    }
    if (distortionEffects.contains(id)) {
        return applyDistortionEffect(image, id, evaluated, localFrame);
    }
    return applyCinematicEffect(image, id, evaluated, localFrame);
}

QImage EffectProcessor::applyTransform(const QImage &input, const TransformState &transform,
                                       double opacity)
{
    if (input.isNull()) {
        return {};
    }
    QImage source = toArgb(input);
    if (!transform.enabled && opacity >= 0.999) {
        return source;
    }
    const double left = std::clamp(transform.cropLeft, 0.0, 0.49);
    const double top = std::clamp(transform.cropTop, 0.0, 0.49);
    const double right = std::clamp(transform.cropRight, 0.0, 0.49);
    const double bottom = std::clamp(transform.cropBottom, 0.0, 0.49);
    if (left + right > 0.0 || top + bottom > 0.0) {
        const QRect crop(static_cast<int>(source.width() * left),
                         static_cast<int>(source.height() * top),
                         std::max(1, static_cast<int>(source.width() * (1.0 - left - right))),
                         std::max(1, static_cast<int>(source.height() * (1.0 - top - bottom))));
        source = source.copy(crop);
    }

    QImage output(input.size(), QImage::Format_ARGB32);
    output.fill(Qt::transparent);
    QPainter painter(&output);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setOpacity(clamp01(transform.opacity * opacity));

    const QPointF anchor(output.width() * transform.anchorX,
                         output.height() * transform.anchorY);
    QTransform matrix;
    matrix.translate(anchor.x() + transform.positionX * output.width(),
                     anchor.y() + transform.positionY * output.height());
    matrix.rotate(transform.rotation);
    matrix.scale(transform.scaleX * (transform.flipHorizontal ? -1.0 : 1.0),
                 transform.scaleY * (transform.flipVertical ? -1.0 : 1.0));
    matrix.translate(-anchor.x(), -anchor.y());
    painter.setTransform(matrix);
    painter.drawImage(0, 0, source);
    return output;
}

QImage EffectProcessor::blur(const QImage &input, double radius)
{
    return gaussianBlur(toArgb(input), radius);
}

void EffectProcessor::applyMask(QImage &image, const MaskDef &mask)
{
    if (image.isNull() || !mask.enabled) {
        return;
    }
    QImage maskImage(image.size(), QImage::Format_ARGB32);
    maskImage.fill(Qt::transparent);
    {
        QPainter painter(&maskImage);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.translate(mask.x * image.width(), mask.y * image.height());
        painter.rotate(mask.rotation);
        painter.translate(-mask.x * image.width(), -mask.y * image.height());
        if (mask.shape == QLatin1String("ellipse")) {
            painter.drawEllipse(QRectF(mask.x * image.width(), mask.y * image.height(),
                                       mask.width * image.width(),
                                       mask.height * image.height()));
        } else if (mask.shape == QLatin1String("polygon") && mask.points.size() >= 3) {
            QPolygonF polygon;
            for (const QPointF &point : mask.points) {
                polygon.append(QPointF(point.x() * image.width(), point.y() * image.height()));
            }
            painter.drawPolygon(polygon);
        } else {
            painter.drawRect(QRectF(mask.x * image.width(), mask.y * image.height(),
                                    mask.width * image.width(), mask.height * image.height()));
        }
    }
    if (mask.feather > 0.0) {
        const double radius =
            mask.feather * std::min(image.width(), image.height()) * 0.5;
        maskImage = gaussianBlur(maskImage, radius);
    }
    if (mask.invert) {
        for (int y = 0; y < maskImage.height(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(maskImage.scanLine(y));
            for (int x = 0; x < maskImage.width(); ++x) {
                const QRgb p = row[x];
                row[x] = qRgba(qRed(p), qGreen(p), qBlue(p), 255 - qAlpha(p));
            }
        }
    }
    multiplyAlpha(image, maskImage, mask.opacity);
}

} // namespace Veyra
