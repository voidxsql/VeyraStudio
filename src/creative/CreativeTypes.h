#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace Veyra {

// ---------------------------------------------------------------------------
// Interpolation and keyframes
// ---------------------------------------------------------------------------

enum class Interpolation {
    Linear,
    Hold,
    EaseIn,
    EaseOut,
    EaseInOut,
    Bezier,
};

QString interpolationKey(Interpolation interpolation);
Interpolation interpolationFromKey(const QString &key, bool *ok = nullptr);
QStringList interpolationKeys();

/// A single animation key. Positions are clip-local frames so trimming and
/// moving a clip keeps its animation attached to the media.
struct Keyframe {
    double frame = 0.0;
    double value = 0.0;
    Interpolation interpolation = Interpolation::Linear;
    // Normalized cubic-bezier handles used when interpolation == Bezier.
    QPointF outHandle{0.42, 0.0};
    QPointF inHandle{0.58, 1.0};

    QJsonObject toJson() const;
    static Keyframe fromJson(const QJsonObject &json);
};

/// One reusable animation channel. Preview and export both call evaluate().
struct AnimatedValue {
    bool animated = false;
    double defaultValue = 0.0;
    QVector<Keyframe> keys;

    [[nodiscard]] double evaluate(double frame) const;
    void sortKeys();
    int indexAt(double frame, double tolerance = 0.01) const;
    void setKey(double frame, double value, Interpolation interpolation = Interpolation::Linear);
    bool removeKey(double frame, double tolerance = 0.01);

    QJsonObject toJson() const;
    static AnimatedValue fromJson(const QJsonObject &json, double fallback = 0.0);
};

/// Mathematically consistent cubic-bezier easing on a normalized 0..1 range.
double cubicBezier(double t, const QPointF &outHandle, const QPointF &inHandle);

// ---------------------------------------------------------------------------
// Effect model
// ---------------------------------------------------------------------------

struct EffectParameterDef {
    QString id;
    QString label;
    QString description;
    QString type = QStringLiteral("float"); // float/int/bool/color/enum/vector2/point/text
    double minimum = 0.0;
    double maximum = 1.0;
    double step = 0.01;
    double defaultValue = 0.0;
    QString defaultText;
    QStringList options;
};

struct EffectDefinition {
    QString id;
    QString name;
    QString description;
    QString category;
    QVector<EffectParameterDef> parameters;
};

struct EffectInstance {
    QString id;
    QString effectId;
    bool enabled = true;
    QVariantMap parameters;
    QHash<QString, AnimatedValue> animations;

    [[nodiscard]] double number(const QString &parameter, double fallback = 0.0) const;
    [[nodiscard]] bool flag(const QString &parameter, bool fallback = false) const;
    [[nodiscard]] QString text(const QString &parameter, const QString &fallback = QString()) const;
    [[nodiscard]] QColor color(const QString &parameter, const QColor &fallback = Qt::white) const;
    [[nodiscard]] QPointF point(const QString &parameter, const QPointF &fallback = {}) const;

    QJsonObject toJson() const;
    static EffectInstance fromJson(const QJsonObject &json);
};

// ---------------------------------------------------------------------------
// Transform, text, mask, speed, transition
// ---------------------------------------------------------------------------

struct TransformState {
    bool enabled = false;
    double positionX = 0.0; // fraction of canvas width, 0 = centred
    double positionY = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    double rotation = 0.0; // degrees, clockwise
    double opacity = 1.0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    // Crop fractions removed from each edge.
    double cropLeft = 0.0;
    double cropTop = 0.0;
    double cropRight = 0.0;
    double cropBottom = 0.0;
    double anchorX = 0.5;
    double anchorY = 0.5;
    bool keepAspect = true;

    QJsonObject toJson() const;
    static TransformState fromJson(const QJsonObject &json);
};

struct TextLayer {
    bool enabled = false;
    QString text;
    QString fontFamily = QStringLiteral("Inter");
    int fontSize = 72;
    int fontWeight = 700;
    bool italic = false;
    QColor color = Qt::white;
    double opacity = 1.0;
    double blur = 0.0; // gaussian blur radius in project pixels
    bool outlineEnabled = false;
    QColor outlineColor = Qt::black;
    double outlineWidth = 2.0;
    bool shadowEnabled = true;
    QColor shadowColor = QColor(0, 0, 0, 180);
    double shadowBlur = 8.0;
    QPointF shadowOffset{3.0, 3.0};
    QString alignment = QStringLiteral("center"); // left/center/right
    double letterSpacing = 0.0;
    double lineSpacing = 1.1;
    double positionX = 0.5; // normalized canvas position
    double positionY = 0.85;
    double rotation = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    QColor backgroundColor = QColor(0, 0, 0, 0);
    double backgroundOpacity = 0.0;
    double padding = 12.0;
    double boxWidth = 0.0;  // 0 = automatic
    double boxHeight = 0.0; // 0 = automatic
    int wrapWidth = 0;      // 0 = automatic

    QJsonObject toJson() const;
    static TextLayer fromJson(const QJsonObject &json);
};

/// One timed caption inside a clip, in clip-local frames. Captions live on the
/// clip so trimming and moving the clip keeps them in sync, and the same data
/// drives preview and export.
struct CaptionCue {
    qint64 startFrame = 0;
    qint64 endFrame = 0; // exclusive
    QString text;

    QJsonObject toJson() const;
    static CaptionCue fromJson(const QJsonObject &json);
};

struct MaskDef {
    bool enabled = false;
    QString shape = QStringLiteral("rectangle"); // rectangle/ellipse/polygon
    double x = 0.2;
    double y = 0.2;
    double width = 0.6;
    double height = 0.6;
    double rotation = 0.0;
    QVector<QPointF> points; // normalized polygon points
    double feather = 0.0;    // fraction of the mask's smaller axis
    bool invert = false;
    double opacity = 1.0;

    QJsonObject toJson() const;
    static MaskDef fromJson(const QJsonObject &json);
};

struct SpeedPoint {
    double time = 0.0; // normalized output time 0..1
    double speed = 1.0;
    Interpolation interpolation = Interpolation::Linear;

    QJsonObject toJson() const;
    static SpeedPoint fromJson(const QJsonObject &json);
};

/// Non-linear time remapping. `points` describe speed as a function of
/// normalized output time; the average speed determines the clip duration and
/// the cumulative integral maps output time to source time.
struct SpeedCurve {
    bool enabled = false;
    bool reverse = false;
    QVector<SpeedPoint> points;

    [[nodiscard]] double averageSpeed() const;
    [[nodiscard]] double speedAt(double outputFraction) const;
    /// Returns the normalized source fraction in [0,1] for an output fraction.
    [[nodiscard]] double sourceFractionAt(double outputFraction) const;
    /// Inverse of sourceFractionAt, used by the decoder to map a decoded
    /// source timestamp back to a timeline frame.
    [[nodiscard]] double outputFractionForSourceFraction(double sourceFraction) const;
    [[nodiscard]] qint64 mapToSourceUs(qint64 sourceInUs, qint64 sourceOutUs,
                                       double outputFraction) const;

    static SpeedCurve preset(const QString &presetId);
    static QStringList presetIds();
    static QString presetLabel(const QString &presetId);

    QJsonObject toJson() const;
    static SpeedCurve fromJson(const QJsonObject &json);
};

struct TransitionDef {
    QString type; // empty = no transition
    double durationFrames = 0.0;
    QString placement = QStringLiteral("center"); // center/in/out
    QVariantMap parameters;

    [[nodiscard]] bool valid(double clipDurationFrames) const;
    QJsonObject toJson() const;
    static TransitionDef fromJson(const QJsonObject &json);
};

/// Everything the creative engine stores for one timeline clip. The struct is
/// pure data: processing lives in EffectProcessor / TimelineRenderer.
struct CreativeClip {
    QVector<EffectInstance> effects;
    TransformState transform;
    SpeedCurve speed;
    TextLayer text;
    /// Timed captions and their shared style. `captionStyle.enabled` toggles
    /// the whole caption track; the cue text overrides `captionStyle.text`.
    QVector<CaptionCue> captions;
    TextLayer captionStyle = [] {
        TextLayer layer;
        layer.fontSize = 54;
        layer.fontWeight = 700;
        layer.positionX = 0.5;
        layer.positionY = 0.86;
        layer.outlineEnabled = true;
        layer.outlineWidth = 2.0;
        layer.backgroundColor = QColor(0, 0, 0, 160);
        layer.backgroundOpacity = 0.45;
        layer.padding = 14.0;
        return layer;
    }();
    MaskDef mask;
    TransitionDef transitionIn;
    TransitionDef transitionOut;
    /// Property animation channels keyed by e.g. "transform.scaleX",
    /// "text.opacity", "mask.opacity".
    QHash<QString, AnimatedValue> animations;

    [[nodiscard]] bool isEmpty() const;
    [[nodiscard]] double effectiveSpeed(double fallback) const;
    [[nodiscard]] double animatedNumber(const QString &key, double fallback,
                                        double localFrame) const;

    QJsonObject toJson() const;
    static CreativeClip fromJson(const QJsonObject &json);
};

// ---------------------------------------------------------------------------
// Beat analysis
// ---------------------------------------------------------------------------

struct BeatMarker {
    qint64 timeUs = 0;
    double strength = 0.0;
    bool manual = false;
};

struct BeatAnalysis {
    QString assetId;
    double bpm = 0.0;
    QVector<BeatMarker> markers;
    double sensitivity = 0.5;

    QJsonObject toJson() const;
    static BeatAnalysis fromJson(const QJsonObject &json);
};

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------

struct CreativePreset {
    QString id;
    QString name;
    QString category; // effects/text/animation/transition/speed
    bool builtIn = false;
    QJsonObject payload;

    QJsonObject toJson() const;
    static CreativePreset fromJson(const QJsonObject &json);
};

QVariantMap parameterToVariant(const QString &type, const QVariant &value);
QVariant variantToParameter(const QString &type, const QVariant &value);

} // namespace Veyra
