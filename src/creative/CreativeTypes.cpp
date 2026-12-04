#include "CreativeTypes.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QVariantList>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace Veyra {

namespace {

QString colorToJsonString(const QColor &color)
{
    return QStringLiteral("#%1").arg(color.rgba(), 8, 16, QLatin1Char('0'));
}

QColor colorFromJsonValue(const QJsonValue &value, const QColor &fallback = Qt::white)
{
    if (value.isString()) {
        const QString text = value.toString();
        const QColor color = text.startsWith(QLatin1Char('#')) ? QColor::fromString(text)
                                                              : QColor(text);
        return color.isValid() ? color : fallback;
    }
    if (value.isDouble()) {
        return QColor::fromRgba(static_cast<QRgb>(value.toDouble()));
    }
    return fallback;
}

QJsonValue variantToJsonValue(const QVariant &value)
{
    if (value.metaType().id() == QMetaType::QColor) {
        return colorToJsonString(value.value<QColor>());
    }
    if (value.metaType().id() == QMetaType::QPointF) {
        const QPointF point = value.toPointF();
        return QJsonArray{point.x(), point.y()};
    }
    if (value.metaType().id() == QMetaType::QVariantList) {
        QJsonArray array;
        for (const QVariant &item : value.toList()) {
            array.append(variantToJsonValue(item));
        }
        return array;
    }
    if (value.metaType().id() == QMetaType::Bool) {
        return value.toBool();
    }
    if (value.metaType().id() == QMetaType::Int || value.metaType().id() == QMetaType::LongLong) {
        return value.toLongLong();
    }
    if (value.metaType().id() == QMetaType::Double
        || value.metaType().id() == QMetaType::Float) {
        return value.toDouble();
    }
    return value.toString();
}

double clampSpeed(double speed)
{
    return std::clamp(speed, 0.01, 32.0);
}

} // namespace

// ---------------------------------------------------------------------------
// Interpolation
// ---------------------------------------------------------------------------

QString interpolationKey(Interpolation interpolation)
{
    switch (interpolation) {
    case Interpolation::Hold:
        return QStringLiteral("hold");
    case Interpolation::EaseIn:
        return QStringLiteral("easeIn");
    case Interpolation::EaseOut:
        return QStringLiteral("easeOut");
    case Interpolation::EaseInOut:
        return QStringLiteral("easeInOut");
    case Interpolation::Bezier:
        return QStringLiteral("bezier");
    case Interpolation::Linear:
    default:
        return QStringLiteral("linear");
    }
}

Interpolation interpolationFromKey(const QString &key, bool *ok)
{
    if (ok) {
        *ok = true;
    }
    if (key == QLatin1String("hold")) {
        return Interpolation::Hold;
    }
    if (key == QLatin1String("easeIn")) {
        return Interpolation::EaseIn;
    }
    if (key == QLatin1String("easeOut")) {
        return Interpolation::EaseOut;
    }
    if (key == QLatin1String("easeInOut")) {
        return Interpolation::EaseInOut;
    }
    if (key == QLatin1String("bezier")) {
        return Interpolation::Bezier;
    }
    if (key == QLatin1String("linear")) {
        return Interpolation::Linear;
    }
    if (ok) {
        *ok = false;
    }
    return Interpolation::Linear;
}

QStringList interpolationKeys()
{
    return {QStringLiteral("linear"), QStringLiteral("hold"), QStringLiteral("easeIn"),
            QStringLiteral("easeOut"), QStringLiteral("easeInOut"), QStringLiteral("bezier")};
}

double cubicBezier(double t, const QPointF &outHandle, const QPointF &inHandle)
{
    t = std::clamp(t, 0.0, 1.0);
    // Control points for the unit cubic-bezier: (0,0), (x1,y1), (x2,y2), (1,1).
    const double x1 = std::clamp(outHandle.x(), 0.0, 1.0);
    const double y1 = outHandle.y();
    const double x2 = std::clamp(inHandle.x(), 0.0, 1.0);
    const double y2 = inHandle.y();

    const auto sampleX = [x1, x2](double s) {
        const double inv = 1.0 - s;
        return 3.0 * inv * inv * s * x1 + 3.0 * inv * s * s * x2 + s * s * s;
    };
    const auto sampleY = [y1, y2](double s) {
        const double inv = 1.0 - s;
        return 3.0 * inv * inv * s * y1 + 3.0 * inv * s * s * y2 + s * s * s;
    };

    // Solve x(s) = t by bisection; x(s) is monotonic because handles are in
    // [0,1]. 24 iterations give sub-pixel accuracy for any practical timeline.
    double low = 0.0;
    double high = 1.0;
    double s = t;
    for (int i = 0; i < 24; ++i) {
        s = (low + high) * 0.5;
        if (sampleX(s) < t) {
            low = s;
        } else {
            high = s;
        }
    }
    return sampleY(s);
}

QJsonObject Keyframe::toJson() const
{
    return QJsonObject{
        {QStringLiteral("frame"), frame},
        {QStringLiteral("value"), value},
        {QStringLiteral("interpolation"), interpolationKey(interpolation)},
        {QStringLiteral("outHandle"), QJsonArray{outHandle.x(), outHandle.y()}},
        {QStringLiteral("inHandle"), QJsonArray{inHandle.x(), inHandle.y()}},
    };
}

Keyframe Keyframe::fromJson(const QJsonObject &json)
{
    Keyframe key;
    key.frame = json.value(QStringLiteral("frame")).toDouble();
    key.value = json.value(QStringLiteral("value")).toDouble();
    bool ok = false;
    key.interpolation =
        interpolationFromKey(json.value(QStringLiteral("interpolation")).toString(), &ok);
    if (!ok) {
        key.interpolation = Interpolation::Linear;
    }
    const QJsonArray out = json.value(QStringLiteral("outHandle")).toArray();
    if (out.size() >= 2) {
        key.outHandle = QPointF(out.at(0).toDouble(), out.at(1).toDouble());
    }
    const QJsonArray in = json.value(QStringLiteral("inHandle")).toArray();
    if (in.size() >= 2) {
        key.inHandle = QPointF(in.at(0).toDouble(), in.at(1).toDouble());
    }
    return key;
}

void AnimatedValue::sortKeys()
{
    std::stable_sort(keys.begin(), keys.end(),
                     [](const Keyframe &a, const Keyframe &b) { return a.frame < b.frame; });
}

int AnimatedValue::indexAt(double frame, double tolerance) const
{
    for (int i = 0; i < keys.size(); ++i) {
        if (std::abs(keys.at(i).frame - frame) <= tolerance) {
            return i;
        }
    }
    return -1;
}

void AnimatedValue::setKey(double frame, double value, Interpolation interpolation)
{
    const int existing = indexAt(frame);
    if (existing >= 0) {
        keys[existing].value = value;
        keys[existing].interpolation = interpolation;
        return;
    }
    Keyframe key;
    key.frame = frame;
    key.value = value;
    key.interpolation = interpolation;
    keys.append(key);
    sortKeys();
}

bool AnimatedValue::removeKey(double frame, double tolerance)
{
    const int index = indexAt(frame, tolerance);
    if (index < 0) {
        return false;
    }
    keys.removeAt(index);
    return true;
}

double AnimatedValue::evaluate(double frame) const
{
    if (!animated || keys.isEmpty()) {
        return defaultValue;
    }
    if (frame <= keys.first().frame) {
        return keys.first().value;
    }
    if (frame >= keys.last().frame) {
        return keys.last().value;
    }
    for (int i = 0; i + 1 < keys.size(); ++i) {
        const Keyframe &a = keys.at(i);
        const Keyframe &b = keys.at(i + 1);
        if (frame < a.frame || frame > b.frame) {
            continue;
        }
        if (b.frame <= a.frame) {
            return b.value;
        }
        if (a.interpolation == Interpolation::Hold) {
            return a.value;
        }
        const double t = (frame - a.frame) / (b.frame - a.frame);
        double eased = t;
        switch (a.interpolation) {
        case Interpolation::EaseIn:
            eased = t * t * t;
            break;
        case Interpolation::EaseOut:
            eased = 1.0 - std::pow(1.0 - t, 3.0);
            break;
        case Interpolation::EaseInOut:
            eased = t < 0.5 ? 4.0 * t * t * t
                            : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
            break;
        case Interpolation::Bezier:
            eased = cubicBezier(t, a.outHandle, a.inHandle);
            break;
        case Interpolation::Hold:
            eased = 0.0;
            break;
        case Interpolation::Linear:
        default:
            break;
        }
        return a.value + (b.value - a.value) * eased;
    }
    return keys.last().value;
}

QJsonObject AnimatedValue::toJson() const
{
    QJsonArray array;
    for (const Keyframe &key : keys) {
        array.append(key.toJson());
    }
    return QJsonObject{
        {QStringLiteral("animated"), animated},
        {QStringLiteral("default"), defaultValue},
        {QStringLiteral("keys"), array},
    };
}

AnimatedValue AnimatedValue::fromJson(const QJsonObject &json, double fallback)
{
    AnimatedValue value;
    value.defaultValue = json.value(QStringLiteral("default")).toDouble(fallback);
    value.animated = json.value(QStringLiteral("animated")).toBool(!json.value(QStringLiteral("keys"))
                                                                       .toArray()
                                                                       .isEmpty());
    for (const QJsonValue &key : json.value(QStringLiteral("keys")).toArray()) {
        if (key.isObject()) {
            value.keys.append(Keyframe::fromJson(key.toObject()));
        }
    }
    value.sortKeys();
    return value;
}

// ---------------------------------------------------------------------------
// Effect instances
// ---------------------------------------------------------------------------

namespace {

QVariant mapValue(const QVariantMap &map, const QString &key)
{
    const auto it = map.constFind(key);
    return it == map.constEnd() ? QVariant() : it.value();
}

} // namespace

double EffectInstance::number(const QString &parameter, double fallback) const
{
    const QVariant value = mapValue(parameters, parameter);
    if (!value.isValid()) {
        return fallback;
    }
    bool ok = false;
    const double result = value.toDouble(&ok);
    return ok ? result : fallback;
}

bool EffectInstance::flag(const QString &parameter, bool fallback) const
{
    const QVariant value = mapValue(parameters, parameter);
    return value.isValid() ? value.toBool() : fallback;
}

QString EffectInstance::text(const QString &parameter, const QString &fallback) const
{
    const QVariant value = mapValue(parameters, parameter);
    return value.isValid() ? value.toString() : fallback;
}

QColor EffectInstance::color(const QString &parameter, const QColor &fallback) const
{
    const QVariant value = mapValue(parameters, parameter);
    if (!value.isValid()) {
        return fallback;
    }
    if (value.metaType().id() == QMetaType::QColor) {
        return value.value<QColor>();
    }
    const QColor parsed = QColor::fromString(value.toString());
    return parsed.isValid() ? parsed : fallback;
}

QPointF EffectInstance::point(const QString &parameter, const QPointF &fallback) const
{
    const QVariant value = mapValue(parameters, parameter);
    if (!value.isValid()) {
        return fallback;
    }
    if (value.metaType().id() == QMetaType::QPointF) {
        return value.toPointF();
    }
    if (value.metaType().id() == QMetaType::QVariantList) {
        const QVariantList list = value.toList();
        return QPointF(list.value(0).toDouble(), list.value(1).toDouble());
    }
    return fallback;
}

QJsonObject EffectInstance::toJson() const
{
    QJsonObject json;
    json.insert(QStringLiteral("id"), id);
    json.insert(QStringLiteral("effectId"), effectId);
    json.insert(QStringLiteral("enabled"), enabled);

    QJsonObject params;
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
        params.insert(it.key(), variantToJsonValue(it.value()));
    }
    json.insert(QStringLiteral("parameters"), params);

    QJsonObject animationJson;
    for (auto it = animations.constBegin(); it != animations.constEnd(); ++it) {
        animationJson.insert(it.key(), it.value().toJson());
    }
    json.insert(QStringLiteral("animations"), animationJson);
    return json;
}

EffectInstance EffectInstance::fromJson(const QJsonObject &json)
{
    EffectInstance instance;
    instance.id = json.value(QStringLiteral("id")).toString();
    instance.effectId = json.value(QStringLiteral("effectId")).toString();
    instance.enabled = json.value(QStringLiteral("enabled")).toBool(true);
    const QJsonObject params = json.value(QStringLiteral("parameters")).toObject();
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        const QJsonValue value = it.value();
        if (value.isBool()) {
            instance.parameters.insert(it.key(), value.toBool());
        } else if (value.isString()) {
            instance.parameters.insert(it.key(), value.toString());
        } else if (value.isArray()) {
            const QJsonArray array = value.toArray();
            instance.parameters.insert(
                it.key(), QPointF(array.at(0).toDouble(),
                                  array.size() > 1 ? array.at(1).toDouble() : 0.0));
        } else {
            instance.parameters.insert(it.key(), value.toDouble());
        }
    }
    const QJsonObject animations = json.value(QStringLiteral("animations")).toObject();
    for (auto it = animations.constBegin(); it != animations.constEnd(); ++it) {
        instance.animations.insert(it.key(),
                                   AnimatedValue::fromJson(it.value().toObject(),
                                                           instance.number(it.key())));
    }
    return instance;
}

// ---------------------------------------------------------------------------
// Transform
// ---------------------------------------------------------------------------

QJsonObject TransformState::toJson() const
{
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("positionX"), positionX},
        {QStringLiteral("positionY"), positionY},
        {QStringLiteral("scaleX"), scaleX},
        {QStringLiteral("scaleY"), scaleY},
        {QStringLiteral("rotation"), rotation},
        {QStringLiteral("opacity"), opacity},
        {QStringLiteral("flipHorizontal"), flipHorizontal},
        {QStringLiteral("flipVertical"), flipVertical},
        {QStringLiteral("cropLeft"), cropLeft},
        {QStringLiteral("cropTop"), cropTop},
        {QStringLiteral("cropRight"), cropRight},
        {QStringLiteral("cropBottom"), cropBottom},
        {QStringLiteral("anchorX"), anchorX},
        {QStringLiteral("anchorY"), anchorY},
        {QStringLiteral("keepAspect"), keepAspect},
    };
}

TransformState TransformState::fromJson(const QJsonObject &json)
{
    TransformState state;
    state.enabled = json.value(QStringLiteral("enabled")).toBool(false);
    state.positionX = json.value(QStringLiteral("positionX")).toDouble(0.0);
    state.positionY = json.value(QStringLiteral("positionY")).toDouble(0.0);
    state.scaleX = json.value(QStringLiteral("scaleX")).toDouble(1.0);
    state.scaleY = json.value(QStringLiteral("scaleY")).toDouble(1.0);
    state.rotation = json.value(QStringLiteral("rotation")).toDouble(0.0);
    state.opacity = std::clamp(json.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0);
    state.flipHorizontal = json.value(QStringLiteral("flipHorizontal")).toBool(false);
    state.flipVertical = json.value(QStringLiteral("flipVertical")).toBool(false);
    state.cropLeft = std::clamp(json.value(QStringLiteral("cropLeft")).toDouble(0.0), 0.0, 0.49);
    state.cropTop = std::clamp(json.value(QStringLiteral("cropTop")).toDouble(0.0), 0.0, 0.49);
    state.cropRight = std::clamp(json.value(QStringLiteral("cropRight")).toDouble(0.0), 0.0, 0.49);
    state.cropBottom = std::clamp(json.value(QStringLiteral("cropBottom")).toDouble(0.0), 0.0, 0.49);
    state.anchorX = std::clamp(json.value(QStringLiteral("anchorX")).toDouble(0.5), 0.0, 1.0);
    state.anchorY = std::clamp(json.value(QStringLiteral("anchorY")).toDouble(0.5), 0.0, 1.0);
    state.keepAspect = json.value(QStringLiteral("keepAspect")).toBool(true);
    return state;
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------

QJsonObject TextLayer::toJson() const
{
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("text"), text},
        {QStringLiteral("fontFamily"), fontFamily},
        {QStringLiteral("fontSize"), fontSize},
        {QStringLiteral("fontWeight"), fontWeight},
        {QStringLiteral("italic"), italic},
        {QStringLiteral("color"), colorToJsonString(color)},
        {QStringLiteral("opacity"), opacity},
        {QStringLiteral("blur"), blur},
        {QStringLiteral("outlineEnabled"), outlineEnabled},
        {QStringLiteral("outlineColor"), colorToJsonString(outlineColor)},
        {QStringLiteral("outlineWidth"), outlineWidth},
        {QStringLiteral("shadowEnabled"), shadowEnabled},
        {QStringLiteral("shadowColor"), colorToJsonString(shadowColor)},
        {QStringLiteral("shadowBlur"), shadowBlur},
        {QStringLiteral("shadowOffset"), QJsonArray{shadowOffset.x(), shadowOffset.y()}},
        {QStringLiteral("alignment"), alignment},
        {QStringLiteral("letterSpacing"), letterSpacing},
        {QStringLiteral("lineSpacing"), lineSpacing},
        {QStringLiteral("positionX"), positionX},
        {QStringLiteral("positionY"), positionY},
        {QStringLiteral("rotation"), rotation},
        {QStringLiteral("scaleX"), scaleX},
        {QStringLiteral("scaleY"), scaleY},
        {QStringLiteral("backgroundColor"), colorToJsonString(backgroundColor)},
        {QStringLiteral("backgroundOpacity"), backgroundOpacity},
        {QStringLiteral("padding"), padding},
        {QStringLiteral("boxWidth"), boxWidth},
        {QStringLiteral("boxHeight"), boxHeight},
        {QStringLiteral("wrapWidth"), wrapWidth},
    };
}

TextLayer TextLayer::fromJson(const QJsonObject &json)
{
    TextLayer layer;
    layer.enabled = json.value(QStringLiteral("enabled")).toBool(false);
    layer.text = json.value(QStringLiteral("text")).toString();
    layer.fontFamily = json.value(QStringLiteral("fontFamily")).toString(QStringLiteral("Inter"));
    layer.fontSize = std::clamp(json.value(QStringLiteral("fontSize")).toInt(72), 1, 2000);
    layer.fontWeight = std::clamp(json.value(QStringLiteral("fontWeight")).toInt(700), 1, 1000);
    layer.italic = json.value(QStringLiteral("italic")).toBool(false);
    layer.color = colorFromJsonValue(json.value(QStringLiteral("color")), Qt::white);
    layer.opacity = std::clamp(json.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0);
    layer.blur = std::max(0.0, json.value(QStringLiteral("blur")).toDouble(0.0));
    layer.outlineEnabled = json.value(QStringLiteral("outlineEnabled")).toBool(false);
    layer.outlineColor = colorFromJsonValue(json.value(QStringLiteral("outlineColor")), Qt::black);
    layer.outlineWidth = std::max(0.0, json.value(QStringLiteral("outlineWidth")).toDouble(2.0));
    layer.shadowEnabled = json.value(QStringLiteral("shadowEnabled")).toBool(true);
    layer.shadowColor =
        colorFromJsonValue(json.value(QStringLiteral("shadowColor")), QColor(0, 0, 0, 180));
    layer.shadowBlur = std::max(0.0, json.value(QStringLiteral("shadowBlur")).toDouble(8.0));
    const QJsonArray offset = json.value(QStringLiteral("shadowOffset")).toArray();
    if (offset.size() >= 2) {
        layer.shadowOffset = QPointF(offset.at(0).toDouble(), offset.at(1).toDouble());
    }
    layer.alignment = json.value(QStringLiteral("alignment")).toString(QStringLiteral("center"));
    layer.letterSpacing = json.value(QStringLiteral("letterSpacing")).toDouble(0.0);
    layer.lineSpacing = json.value(QStringLiteral("lineSpacing")).toDouble(1.1);
    layer.positionX = json.value(QStringLiteral("positionX")).toDouble(0.5);
    layer.positionY = json.value(QStringLiteral("positionY")).toDouble(0.85);
    layer.rotation = json.value(QStringLiteral("rotation")).toDouble(0.0);
    layer.scaleX = json.value(QStringLiteral("scaleX")).toDouble(1.0);
    layer.scaleY = json.value(QStringLiteral("scaleY")).toDouble(1.0);
    layer.backgroundColor =
        colorFromJsonValue(json.value(QStringLiteral("backgroundColor")), QColor(0, 0, 0, 0));
    layer.backgroundOpacity =
        std::clamp(json.value(QStringLiteral("backgroundOpacity")).toDouble(0.0), 0.0, 1.0);
    layer.padding = std::max(0.0, json.value(QStringLiteral("padding")).toDouble(12.0));
    layer.boxWidth = std::max(0.0, json.value(QStringLiteral("boxWidth")).toDouble(0.0));
    layer.boxHeight = std::max(0.0, json.value(QStringLiteral("boxHeight")).toDouble(0.0));
    layer.wrapWidth = std::max(0, json.value(QStringLiteral("wrapWidth")).toInt(0));
    return layer;
}

// ---------------------------------------------------------------------------
// Captions
// ---------------------------------------------------------------------------

QJsonObject CaptionCue::toJson() const
{
    return QJsonObject{
        {QStringLiteral("startFrame"), startFrame},
        {QStringLiteral("endFrame"), endFrame},
        {QStringLiteral("text"), text},
    };
}

CaptionCue CaptionCue::fromJson(const QJsonObject &json)
{
    CaptionCue cue;
    cue.startFrame =
        std::max<qint64>(0, static_cast<qint64>(json.value(QStringLiteral("startFrame")).toDouble()));
    cue.endFrame =
        std::max<qint64>(cue.startFrame + 1,
                         static_cast<qint64>(json.value(QStringLiteral("endFrame")).toDouble()));
    cue.text = json.value(QStringLiteral("text")).toString();
    return cue;
}

// ---------------------------------------------------------------------------
// Mask
// ---------------------------------------------------------------------------

QJsonObject MaskDef::toJson() const
{
    QJsonArray polygon;
    for (const QPointF &point : points) {
        polygon.append(QJsonArray{point.x(), point.y()});
    }
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("shape"), shape},
        {QStringLiteral("x"), x},
        {QStringLiteral("y"), y},
        {QStringLiteral("width"), width},
        {QStringLiteral("height"), height},
        {QStringLiteral("rotation"), rotation},
        {QStringLiteral("points"), polygon},
        {QStringLiteral("feather"), feather},
        {QStringLiteral("invert"), invert},
        {QStringLiteral("opacity"), opacity},
    };
}

MaskDef MaskDef::fromJson(const QJsonObject &json)
{
    MaskDef mask;
    mask.enabled = json.value(QStringLiteral("enabled")).toBool(false);
    mask.shape = json.value(QStringLiteral("shape")).toString(QStringLiteral("rectangle"));
    mask.x = std::clamp(json.value(QStringLiteral("x")).toDouble(0.2), -1.0, 2.0);
    mask.y = std::clamp(json.value(QStringLiteral("y")).toDouble(0.2), -1.0, 2.0);
    mask.width = std::clamp(json.value(QStringLiteral("width")).toDouble(0.6), 0.0, 2.0);
    mask.height = std::clamp(json.value(QStringLiteral("height")).toDouble(0.6), 0.0, 2.0);
    mask.rotation = json.value(QStringLiteral("rotation")).toDouble(0.0);
    for (const QJsonValue &value : json.value(QStringLiteral("points")).toArray()) {
        const QJsonArray pair = value.toArray();
        if (pair.size() >= 2) {
            mask.points.append(QPointF(pair.at(0).toDouble(), pair.at(1).toDouble()));
        }
    }
    mask.feather = std::clamp(json.value(QStringLiteral("feather")).toDouble(0.0), 0.0, 0.5);
    mask.invert = json.value(QStringLiteral("invert")).toBool(false);
    mask.opacity = std::clamp(json.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0);
    return mask;
}

// ---------------------------------------------------------------------------
// Speed curve
// ---------------------------------------------------------------------------

QJsonObject SpeedPoint::toJson() const
{
    return QJsonObject{
        {QStringLiteral("time"), time},
        {QStringLiteral("speed"), speed},
        {QStringLiteral("interpolation"), interpolationKey(interpolation)},
    };
}

SpeedPoint SpeedPoint::fromJson(const QJsonObject &json)
{
    SpeedPoint point;
    point.time = std::clamp(json.value(QStringLiteral("time")).toDouble(0.0), 0.0, 1.0);
    point.speed = clampSpeed(json.value(QStringLiteral("speed")).toDouble(1.0));
    bool ok = false;
    point.interpolation =
        interpolationFromKey(json.value(QStringLiteral("interpolation")).toString(), &ok);
    if (!ok) {
        point.interpolation = Interpolation::Linear;
    }
    return point;
}

double SpeedCurve::speedAt(double outputFraction) const
{
    if (points.isEmpty()) {
        return 1.0;
    }
    QVector<SpeedPoint> sorted = points;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const SpeedPoint &a, const SpeedPoint &b) { return a.time < b.time; });
    const double u = std::clamp(outputFraction, 0.0, 1.0);
    if (u <= sorted.first().time) {
        return clampSpeed(sorted.first().speed);
    }
    if (u >= sorted.last().time) {
        return clampSpeed(sorted.last().speed);
    }
    for (int i = 0; i + 1 < sorted.size(); ++i) {
        const SpeedPoint &a = sorted.at(i);
        const SpeedPoint &b = sorted.at(i + 1);
        if (u < a.time || u > b.time) {
            continue;
        }
        if (b.time <= a.time) {
            return clampSpeed(b.speed);
        }
        const double t = (u - a.time) / (b.time - a.time);
        double eased = t;
        switch (a.interpolation) {
        case Interpolation::Hold:
            eased = 0.0;
            break;
        case Interpolation::EaseIn:
            eased = t * t * t;
            break;
        case Interpolation::EaseOut:
            eased = 1.0 - std::pow(1.0 - t, 3.0);
            break;
        case Interpolation::EaseInOut:
            eased = t < 0.5 ? 4.0 * t * t * t
                            : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
            break;
        case Interpolation::Bezier:
            eased = cubicBezier(t, QPointF(0.42, 0.0), QPointF(0.58, 1.0));
            break;
        case Interpolation::Linear:
        default:
            break;
        }
        return clampSpeed(a.speed + (b.speed - a.speed) * eased);
    }
    return clampSpeed(sorted.last().speed);
}

namespace {

double integrateSpeed(const SpeedCurve &curve, double from, double to)
{
    if (to <= from) {
        return 0.0;
    }
    constexpr int kSteps = 192;
    const double step = (to - from) / kSteps;
    double sum = 0.0;
    for (int i = 0; i <= kSteps; ++i) {
        const double x = from + step * i;
        const double weight = (i == 0 || i == kSteps) ? 0.5 : 1.0;
        sum += weight * curve.speedAt(x);
    }
    return sum * step;
}

} // namespace

double SpeedCurve::averageSpeed() const
{
    if (points.isEmpty()) {
        return 1.0;
    }
    const double total = integrateSpeed(*this, 0.0, 1.0);
    return total > 0.0 ? total : 1.0;
}

double SpeedCurve::sourceFractionAt(double outputFraction) const
{
    if (points.isEmpty()) {
        return std::clamp(outputFraction, 0.0, 1.0);
    }
    const double u = std::clamp(outputFraction, 0.0, 1.0);
    const double total = integrateSpeed(*this, 0.0, 1.0);
    if (total <= 0.0) {
        return u;
    }
    double fraction = integrateSpeed(*this, 0.0, u) / total;
    fraction = std::clamp(fraction, 0.0, 1.0);
    return reverse ? 1.0 - fraction : fraction;
}

qint64 SpeedCurve::mapToSourceUs(qint64 sourceInUs, qint64 sourceOutUs,
                                 double outputFraction) const
{
    const qint64 span = std::max<qint64>(1, sourceOutUs - sourceInUs);
    const double fraction = sourceFractionAt(outputFraction);
    return sourceInUs + static_cast<qint64>(std::llround(fraction * span));
}

double SpeedCurve::outputFractionForSourceFraction(double sourceFraction) const
{
    if (points.isEmpty()) {
        const double fraction = std::clamp(sourceFraction, 0.0, 1.0);
        return reverse ? 1.0 - fraction : fraction;
    }
    const double total = integrateSpeed(*this, 0.0, 1.0);
    if (total <= 0.0) {
        return std::clamp(sourceFraction, 0.0, 1.0);
    }
    const double target = reverse ? 1.0 - std::clamp(sourceFraction, 0.0, 1.0)
                                  : std::clamp(sourceFraction, 0.0, 1.0);
    double low = 0.0;
    double high = 1.0;
    for (int i = 0; i < 32; ++i) {
        const double mid = (low + high) * 0.5;
        const double fraction = integrateSpeed(*this, 0.0, mid) / total;
        if (fraction < target) {
            low = mid;
        } else {
            high = mid;
        }
    }
    return (low + high) * 0.5;
}

SpeedCurve SpeedCurve::preset(const QString &presetId)
{
    SpeedCurve curve;
    curve.enabled = true;
    const auto point = [](double time, double speed) {
        SpeedPoint p;
        p.time = time;
        p.speed = speed;
        p.interpolation = Interpolation::EaseInOut;
        return p;
    };
    if (presetId == QLatin1String("slowMotion")) {
        curve.points = {point(0.0, 0.5), point(1.0, 0.5)};
    } else if (presetId == QLatin1String("fastMotion")) {
        curve.points = {point(0.0, 2.0), point(1.0, 2.0)};
    } else if (presetId == QLatin1String("smoothAcceleration")) {
        curve.points = {point(0.0, 0.5), point(0.5, 1.0), point(1.0, 3.0)};
    } else if (presetId == QLatin1String("smoothDeceleration")) {
        curve.points = {point(0.0, 3.0), point(0.5, 1.0), point(1.0, 0.5)};
    } else if (presetId == QLatin1String("dramaticSlowMotion")) {
        curve.points = {point(0.0, 0.25), point(0.15, 0.25), point(0.5, 0.6),
                        point(0.85, 0.25), point(1.0, 0.25)};
    } else if (presetId == QLatin1String("speedRamp")) {
        curve.points = {point(0.0, 0.5), point(0.5, 1.5), point(1.0, 0.5)};
    } else if (presetId == QLatin1String("fastSlowFast")) {
        curve.points = {point(0.0, 3.0), point(0.5, 0.4), point(1.0, 3.0)};
    } else if (presetId == QLatin1String("slowFastSlow")) {
        curve.points = {point(0.0, 0.4), point(0.5, 3.0), point(1.0, 0.4)};
    } else if (presetId == QLatin1String("beatOrientedRamp")) {
        curve.points = {point(0.0, 1.0), point(0.25, 0.5), point(0.5, 1.5),
                        point(0.75, 0.75), point(1.0, 1.0)};
    } else {
        curve.points = {point(0.0, 1.0), point(1.0, 1.0)};
    }
    return curve;
}

QStringList SpeedCurve::presetIds()
{
    return {QStringLiteral("slowMotion"),      QStringLiteral("fastMotion"),
            QStringLiteral("smoothAcceleration"), QStringLiteral("smoothDeceleration"),
            QStringLiteral("dramaticSlowMotion"), QStringLiteral("speedRamp"),
            QStringLiteral("fastSlowFast"),    QStringLiteral("slowFastSlow"),
            QStringLiteral("beatOrientedRamp")};
}

QString SpeedCurve::presetLabel(const QString &presetId)
{
    if (presetId == QLatin1String("slowMotion")) {
        return QStringLiteral("Slow Motion");
    }
    if (presetId == QLatin1String("fastMotion")) {
        return QStringLiteral("Fast Motion");
    }
    if (presetId == QLatin1String("smoothAcceleration")) {
        return QStringLiteral("Smooth Acceleration");
    }
    if (presetId == QLatin1String("smoothDeceleration")) {
        return QStringLiteral("Smooth Deceleration");
    }
    if (presetId == QLatin1String("dramaticSlowMotion")) {
        return QStringLiteral("Dramatic Slow Motion");
    }
    if (presetId == QLatin1String("speedRamp")) {
        return QStringLiteral("Speed Ramp");
    }
    if (presetId == QLatin1String("fastSlowFast")) {
        return QStringLiteral("Fast-Slow-Fast");
    }
    if (presetId == QLatin1String("slowFastSlow")) {
        return QStringLiteral("Slow-Fast-Slow");
    }
    if (presetId == QLatin1String("beatOrientedRamp")) {
        return QStringLiteral("Beat-Oriented Ramp");
    }
    return presetId;
}

QJsonObject SpeedCurve::toJson() const
{
    QJsonArray array;
    for (const SpeedPoint &point : points) {
        array.append(point.toJson());
    }
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("reverse"), reverse},
        {QStringLiteral("points"), array},
    };
}

SpeedCurve SpeedCurve::fromJson(const QJsonObject &json)
{
    SpeedCurve curve;
    curve.enabled = json.value(QStringLiteral("enabled")).toBool(false);
    curve.reverse = json.value(QStringLiteral("reverse")).toBool(false);
    for (const QJsonValue &value : json.value(QStringLiteral("points")).toArray()) {
        if (value.isObject()) {
            curve.points.append(SpeedPoint::fromJson(value.toObject()));
        }
    }
    std::stable_sort(curve.points.begin(), curve.points.end(),
                     [](const SpeedPoint &a, const SpeedPoint &b) { return a.time < b.time; });
    return curve;
}

// ---------------------------------------------------------------------------
// Transition
// ---------------------------------------------------------------------------

bool TransitionDef::valid(double clipDurationFrames) const
{
    if (type.isEmpty() || durationFrames < 0.5) {
        return false;
    }
    if (clipDurationFrames > 0.0) {
        return durationFrames <= clipDurationFrames;
    }
    return true;
}

QJsonObject TransitionDef::toJson() const
{
    QJsonObject params;
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
        params.insert(it.key(), variantToJsonValue(it.value()));
    }
    return QJsonObject{
        {QStringLiteral("type"), type},
        {QStringLiteral("durationFrames"), durationFrames},
        {QStringLiteral("placement"), placement},
        {QStringLiteral("parameters"), params},
        {QStringLiteral("enabled"), !type.isEmpty() && durationFrames > 0.0},
    };
}

TransitionDef TransitionDef::fromJson(const QJsonObject &json)
{
    TransitionDef transition;
    transition.type = json.value(QStringLiteral("type")).toString();
    transition.durationFrames = std::max(0.0, json.value(QStringLiteral("durationFrames")).toDouble(0.0));
    transition.placement = json.value(QStringLiteral("placement")).toString(QStringLiteral("center"));
    const QJsonObject params = json.value(QStringLiteral("parameters")).toObject();
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        const QJsonValue value = it.value();
        if (value.isBool()) {
            transition.parameters.insert(it.key(), value.toBool());
        } else if (value.isString()) {
            transition.parameters.insert(it.key(), value.toString());
        } else if (value.isArray()) {
            const QJsonArray pair = value.toArray();
            transition.parameters.insert(
                it.key(), QPointF(pair.at(0).toDouble(),
                                  pair.size() > 1 ? pair.at(1).toDouble() : 0.0));
        } else {
            transition.parameters.insert(it.key(), value.toDouble());
        }
    }
    return transition;
}

// ---------------------------------------------------------------------------
// CreativeClip
// ---------------------------------------------------------------------------

bool CreativeClip::isEmpty() const
{
    return effects.isEmpty() && !transform.enabled && !speed.enabled && !text.enabled
           && !mask.enabled && transitionIn.type.isEmpty() && transitionOut.type.isEmpty()
           && animations.isEmpty() && captions.isEmpty() && !captionStyle.enabled;
}

double CreativeClip::effectiveSpeed(double fallback) const
{
    if (speed.enabled && !speed.points.isEmpty()) {
        return std::clamp(speed.averageSpeed(), 0.01, 32.0);
    }
    return fallback;
}

double CreativeClip::animatedNumber(const QString &key, double fallback, double localFrame) const
{
    const auto it = animations.constFind(key);
    if (it != animations.constEnd() && it.value().animated) {
        return it.value().evaluate(localFrame);
    }
    return fallback;
}

QJsonObject CreativeClip::toJson() const
{
    QJsonArray effectArray;
    for (const EffectInstance &effect : effects) {
        effectArray.append(effect.toJson());
    }
    QJsonArray captionArray;
    for (const CaptionCue &cue : captions) {
        captionArray.append(cue.toJson());
    }
    QJsonObject animationJson;
    for (auto it = animations.constBegin(); it != animations.constEnd(); ++it) {
        animationJson.insert(it.key(), it.value().toJson());
    }
    return QJsonObject{
        {QStringLiteral("effects"), effectArray},
        {QStringLiteral("transform"), transform.toJson()},
        {QStringLiteral("speed"), speed.toJson()},
        {QStringLiteral("text"), text.toJson()},
        {QStringLiteral("captions"), captionArray},
        {QStringLiteral("captionStyle"), captionStyle.toJson()},
        {QStringLiteral("mask"), mask.toJson()},
        {QStringLiteral("transitionIn"), transitionIn.toJson()},
        {QStringLiteral("transitionOut"), transitionOut.toJson()},
        {QStringLiteral("animations"), animationJson},
    };
}

CreativeClip CreativeClip::fromJson(const QJsonObject &json)
{
    CreativeClip clip;
    for (const QJsonValue &value : json.value(QStringLiteral("effects")).toArray()) {
        if (value.isObject()) {
            clip.effects.append(EffectInstance::fromJson(value.toObject()));
        }
    }
    clip.transform = TransformState::fromJson(json.value(QStringLiteral("transform")).toObject());
    clip.speed = SpeedCurve::fromJson(json.value(QStringLiteral("speed")).toObject());
    clip.text = TextLayer::fromJson(json.value(QStringLiteral("text")).toObject());
    for (const QJsonValue &value : json.value(QStringLiteral("captions")).toArray()) {
        if (value.isObject()) {
            clip.captions.append(CaptionCue::fromJson(value.toObject()));
        }
    }
    if (json.contains(QStringLiteral("captionStyle"))) {
        clip.captionStyle =
            TextLayer::fromJson(json.value(QStringLiteral("captionStyle")).toObject());
    }
    clip.mask = MaskDef::fromJson(json.value(QStringLiteral("mask")).toObject());
    clip.transitionIn =
        TransitionDef::fromJson(json.value(QStringLiteral("transitionIn")).toObject());
    clip.transitionOut =
        TransitionDef::fromJson(json.value(QStringLiteral("transitionOut")).toObject());
    const QJsonObject animations = json.value(QStringLiteral("animations")).toObject();
    for (auto it = animations.constBegin(); it != animations.constEnd(); ++it) {
        clip.animations.insert(it.key(), AnimatedValue::fromJson(it.value().toObject()));
    }
    return clip;
}

// ---------------------------------------------------------------------------
// Beat analysis
// ---------------------------------------------------------------------------

QJsonObject BeatAnalysis::toJson() const
{
    QJsonArray array;
    for (const BeatMarker &marker : markers) {
        array.append(QJsonObject{
            {QStringLiteral("timeUs"), marker.timeUs},
            {QStringLiteral("strength"), marker.strength},
            {QStringLiteral("manual"), marker.manual},
        });
    }
    return QJsonObject{
        {QStringLiteral("assetId"), assetId},
        {QStringLiteral("bpm"), bpm},
        {QStringLiteral("sensitivity"), sensitivity},
        {QStringLiteral("markers"), array},
    };
}

BeatAnalysis BeatAnalysis::fromJson(const QJsonObject &json)
{
    BeatAnalysis analysis;
    analysis.assetId = json.value(QStringLiteral("assetId")).toString();
    analysis.bpm = json.value(QStringLiteral("bpm")).toDouble(0.0);
    analysis.sensitivity = std::clamp(json.value(QStringLiteral("sensitivity")).toDouble(0.5),
                                      0.0, 1.0);
    for (const QJsonValue &value : json.value(QStringLiteral("markers")).toArray()) {
        const QJsonObject object = value.toObject();
        BeatMarker marker;
        marker.timeUs = static_cast<qint64>(object.value(QStringLiteral("timeUs")).toDouble());
        marker.strength = object.value(QStringLiteral("strength")).toDouble();
        marker.manual = object.value(QStringLiteral("manual")).toBool();
        analysis.markers.append(marker);
    }
    return analysis;
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------

QJsonObject CreativePreset::toJson() const
{
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("category"), category},
        {QStringLiteral("builtIn"), builtIn},
        {QStringLiteral("payload"), payload},
    };
}

CreativePreset CreativePreset::fromJson(const QJsonObject &json)
{
    CreativePreset preset;
    preset.id = json.value(QStringLiteral("id")).toString();
    preset.name = json.value(QStringLiteral("name")).toString();
    preset.category = json.value(QStringLiteral("category")).toString();
    preset.builtIn = json.value(QStringLiteral("builtIn")).toBool(false);
    preset.payload = json.value(QStringLiteral("payload")).toObject();
    return preset;
}

QVariantMap parameterToVariant(const QString &type, const QVariant &value)
{
    QVariantMap map;
    map.insert(QStringLiteral("type"), type);
    map.insert(QStringLiteral("value"), value);
    return map;
}

QVariant variantToParameter(const QString &type, const QVariant &value)
{
    Q_UNUSED(type);
    return value;
}

} // namespace Veyra
