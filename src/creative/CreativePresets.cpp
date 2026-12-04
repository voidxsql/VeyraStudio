#include "CreativePresets.h"

#include "EffectRegistry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>
#include <QVariantMap>

#include <initializer_list>
#include <tuple>

namespace Veyra {
namespace {

constexpr int kPresetFormatVersion = 1;

EffectInstance effect(const QString &effectId, const QVariantMap &parameters)
{
    EffectInstance instance = EffectRegistry::create(effectId);
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
        instance.parameters.insert(it.key(), it.value());
    }
    return instance;
}

Keyframe key(double frame, double value, Interpolation interpolation = Interpolation::EaseInOut)
{
    Keyframe k;
    k.frame = frame;
    k.value = value;
    k.interpolation = interpolation;
    return k;
}

QJsonObject clipJson(const QVector<EffectInstance> &effects = {},
                     const TransformState &transform = {},
                     const SpeedCurve &speed = {}, const TextLayer &text = {},
                     const MaskDef &mask = {}, const TransitionDef &transitionIn = {},
                     const TransitionDef &transitionOut = {},
                     const QHash<QString, AnimatedValue> &animations = {})
{
    CreativeClip clip;
    clip.effects = effects;
    clip.transform = transform;
    clip.speed = speed;
    clip.text = text;
    clip.mask = mask;
    clip.transitionIn = transitionIn;
    clip.transitionOut = transitionOut;
    clip.animations = animations;
    return clip.toJson();
}

CreativePreset preset(const QString &id, const QString &name, const QString &category,
                      const QJsonObject &payload)
{
    CreativePreset result;
    result.id = id;
    result.name = name;
    result.category = category;
    result.builtIn = true;
    result.payload = payload;
    return result;
}

} // namespace

const QVector<CreativePreset> &CreativePresets::builtIn()
{
    static const QVector<CreativePreset> presets = [] {
        QVector<CreativePreset> list;

        list.append(preset(
            QStringLiteral("look.cinematic"), QStringLiteral("Cinematic"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("colorBalance"),
                             {{QStringLiteral("red"), 0.04}, {QStringLiteral("green"), 0.0},
                              {QStringLiteral("blue"), -0.03}}),
                      effect(QStringLiteral("contrast"), {{QStringLiteral("amount"), 0.12}}),
                      effect(QStringLiteral("saturation"), {{QStringLiteral("amount"), 1.08}}),
                      effect(QStringLiteral("vignette"),
                             {{QStringLiteral("amount"), 0.35},
                              {QStringLiteral("softness"), 0.55}}),
                      effect(QStringLiteral("filmGrain"),
                             {{QStringLiteral("amount"), 0.12}})})));

        list.append(preset(
            QStringLiteral("look.vintage"), QStringLiteral("Vintage Film"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("retroFilm"), {{QStringLiteral("amount"), 0.75}}),
                      effect(QStringLiteral("lightLeak"), {{QStringLiteral("amount"), 0.28}}),
                      effect(QStringLiteral("softFocus"),
                             {{QStringLiteral("radius"), 4.0},
                              {QStringLiteral("amount"), 0.25}})})));

        list.append(preset(
            QStringLiteral("look.glitch"), QStringLiteral("Digital Glitch"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("digitalGlitch"),
                             {{QStringLiteral("amount"), 0.35},
                              {QStringLiteral("seed"), 7}}),
                      effect(QStringLiteral("rgbSplit"),
                             {{QStringLiteral("distance"), 3.0},
                              {QStringLiteral("angle"), 0.0}}),
                      effect(QStringLiteral("noise"), {{QStringLiteral("amount"), 0.15}})})));

        list.append(preset(
            QStringLiteral("look.dreamy"), QStringLiteral("Dreamy Glow"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("softFocus"),
                             {{QStringLiteral("radius"), 12.0},
                              {QStringLiteral("amount"), 0.4}}),
                      effect(QStringLiteral("glow"), {{QStringLiteral("intensity"), 0.35}}),
                      effect(QStringLiteral("saturation"), {{QStringLiteral("amount"), 1.12}})})));

        list.append(preset(
            QStringLiteral("look.noir"), QStringLiteral("Black & White"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("saturation"), {{QStringLiteral("amount"), 0.0}}),
                      effect(QStringLiteral("contrast"), {{QStringLiteral("amount"), 0.22}}),
                      effect(QStringLiteral("vignette"), {{QStringLiteral("amount"), 0.45}}),
                      effect(QStringLiteral("filmGrain"),
                             {{QStringLiteral("amount"), 0.2}})})));

        list.append(preset(
            QStringLiteral("look.tealOrange"), QStringLiteral("Teal & Orange"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("colorBalance"),
                             {{QStringLiteral("red"), 0.10}, {QStringLiteral("green"), 0.0},
                              {QStringLiteral("blue"), -0.08}}),
                      effect(QStringLiteral("temperature"),
                             {{QStringLiteral("amount"), 0.12}}),
                      effect(QStringLiteral("contrast"), {{QStringLiteral("amount"), 0.16}}),
                      effect(QStringLiteral("saturation"),
                             {{QStringLiteral("amount"), 1.12}})})));

        list.append(preset(
            QStringLiteral("look.warmSunset"), QStringLiteral("Warm Sunset"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("temperature"),
                             {{QStringLiteral("amount"), 0.28}}),
                      effect(QStringLiteral("tint"), {{QStringLiteral("amount"), 0.10}}),
                      effect(QStringLiteral("highlights"),
                             {{QStringLiteral("amount"), -0.12}}),
                      effect(QStringLiteral("glow"), {{QStringLiteral("intensity"), 0.25}})})));

        list.append(preset(
            QStringLiteral("look.coldNight"), QStringLiteral("Cold Night"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("temperature"),
                             {{QStringLiteral("amount"), -0.30}}),
                      effect(QStringLiteral("shadows"),
                             {{QStringLiteral("amount"), -0.16}}),
                      effect(QStringLiteral("contrast"), {{QStringLiteral("amount"), 0.14}}),
                      effect(QStringLiteral("vignette"),
                             {{QStringLiteral("amount"), 0.35}})})));

        list.append(preset(
            QStringLiteral("look.retro80s"), QStringLiteral("Retro 80s"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("duotone"),
                             {{QStringLiteral("amount"), 0.35}}),
                      effect(QStringLiteral("chromaticAberration"),
                             {{QStringLiteral("amount"), 3.0}}),
                      effect(QStringLiteral("scanlines"),
                             {{QStringLiteral("amount"), 0.28},
                              {QStringLiteral("spacing"), 3}}),
                      effect(QStringLiteral("saturation"),
                             {{QStringLiteral("amount"), 1.18}})})));

        list.append(preset(
            QStringLiteral("look.softPastel"), QStringLiteral("Soft Pastel"),
            QStringLiteral("effects"),
            clipJson({effect(QStringLiteral("fade"), {{QStringLiteral("amount"), 0.28}}),
                      effect(QStringLiteral("saturation"),
                             {{QStringLiteral("amount"), 0.86}}),
                      effect(QStringLiteral("softFocus"),
                             {{QStringLiteral("radius"), 8.0},
                              {QStringLiteral("amount"), 0.18}})})));

        TextLayer title;
        title.enabled = true;
        title.text = QStringLiteral("Your title");
        title.fontSize = 96;
        title.fontWeight = 800;
        title.positionY = 0.5;
        title.shadowEnabled = true;
        QHash<QString, AnimatedValue> titleAnimations;
        titleAnimations.insert(QStringLiteral("text.scaleX"),
                               AnimatedValue{true, 1.0,
                                             {key(0.0, 0.72, Interpolation::EaseOut),
                                              key(14.0, 1.0, Interpolation::EaseOut)}});
        titleAnimations.insert(QStringLiteral("text.scaleY"),
                               AnimatedValue{true, 1.0,
                                             {key(0.0, 0.72, Interpolation::EaseOut),
                                              key(14.0, 1.0, Interpolation::EaseOut)}});
        titleAnimations.insert(QStringLiteral("text.opacity"),
                               AnimatedValue{true, 1.0,
                                             {key(0.0, 0.0, Interpolation::EaseOut),
                                              key(10.0, 1.0, Interpolation::EaseOut)}});
        list.append(preset(QStringLiteral("text.titlePop"), QStringLiteral("Title Pop"),
                           QStringLiteral("text"), clipJson({}, {}, {}, title, {}, {}, {},
                                                            titleAnimations)));

        TextLayer lowerThird;
        lowerThird.enabled = true;
        lowerThird.text = QStringLiteral("Name\nRole");
        lowerThird.fontSize = 54;
        lowerThird.fontWeight = 600;
        lowerThird.alignment = QStringLiteral("left");
        lowerThird.positionX = 0.12;
        lowerThird.positionY = 0.78;
        lowerThird.backgroundColor = QColor(10, 12, 18, 220);
        lowerThird.backgroundOpacity = 0.85;
        lowerThird.padding = 20.0;
        list.append(preset(QStringLiteral("text.lowerThird"), QStringLiteral("Lower Third"),
                           QStringLiteral("text"), clipJson({}, {}, {}, lowerThird)));

        TextLayer typewriter;
        typewriter.enabled = true;
        typewriter.text = QStringLiteral("Typing one character at a time…");
        typewriter.fontSize = 60;
        typewriter.alignment = QStringLiteral("left");
        typewriter.positionX = 0.5;
        typewriter.positionY = 0.82;
        QHash<QString, AnimatedValue> typeAnimations;
        typeAnimations.insert(QStringLiteral("text.reveal"),
                              AnimatedValue{true, 1.0,
                                            {key(0.0, 0.0, Interpolation::Linear),
                                             key(48.0, 1.0, Interpolation::Linear)}});
        list.append(preset(QStringLiteral("text.typewriter"), QStringLiteral("Typewriter"),
                           QStringLiteral("text"),
                           clipJson({}, {}, {}, typewriter, {}, {}, {}, typeAnimations)));

        TextLayer subtitle;
        subtitle.enabled = true;
        subtitle.text = QStringLiteral("Subtitle text");
        subtitle.fontSize = 42;
        subtitle.fontWeight = 500;
        subtitle.positionY = 0.9;
        subtitle.outlineEnabled = true;
        subtitle.outlineWidth = 1.5;
        list.append(preset(QStringLiteral("text.subtitle"), QStringLiteral("Subtitle"),
                           QStringLiteral("text"), clipJson({}, {}, {}, subtitle)));

        for (const auto &[id, name, scale, startX, startY, endX, endY] :
             std::initializer_list<std::tuple<QString, QString, double, double, double, double,
                                              double>>{
                 {QStringLiteral("anim.slowZoom"), QStringLiteral("Slow Zoom"),
                  1.12, 0.0, 0.0, 0.0, 0.0},
                 {QStringLiteral("anim.kenBurns"), QStringLiteral("Ken Burns"),
                  1.18, -0.04, -0.03, 0.04, 0.03},
             }) {
            TransformState transform;
            transform.enabled = true;
            QHash<QString, AnimatedValue> animations;
            animations.insert(QStringLiteral("transform.scaleX"),
                              AnimatedValue{true, 1.0,
                                            {key(0.0, 1.0, Interpolation::Linear),
                                             key(120.0, scale, Interpolation::Linear)}});
            animations.insert(QStringLiteral("transform.scaleY"),
                              AnimatedValue{true, 1.0,
                                            {key(0.0, 1.0, Interpolation::Linear),
                                             key(120.0, scale, Interpolation::Linear)}});
            animations.insert(QStringLiteral("transform.positionX"),
                              AnimatedValue{true, 0.0,
                                            {key(0.0, startX, Interpolation::Linear),
                                             key(120.0, endX, Interpolation::Linear)}});
            animations.insert(QStringLiteral("transform.positionY"),
                              AnimatedValue{true, 0.0,
                                            {key(0.0, startY, Interpolation::Linear),
                                             key(120.0, endY, Interpolation::Linear)}});
            list.append(preset(id, name, QStringLiteral("animation"),
                               clipJson({}, transform, {}, {}, {}, {}, {}, animations)));
        }

        TransformState fadeIn;
        fadeIn.enabled = true;
        QHash<QString, AnimatedValue> fadeAnimations;
        fadeAnimations.insert(QStringLiteral("transform.opacity"),
                              AnimatedValue{true, 1.0,
                                            {key(0.0, 0.0, Interpolation::EaseOut),
                                             key(12.0, 1.0, Interpolation::EaseOut)}});
        list.append(preset(QStringLiteral("anim.fadeIn"), QStringLiteral("Fade In"),
                           QStringLiteral("animation"),
                           clipJson({}, fadeIn, {}, {}, {}, {}, {}, fadeAnimations)));

        list.append(preset(
            QStringLiteral("anim.handheld"), QStringLiteral("Handheld Camera"),
            QStringLiteral("animation"),
            clipJson({effect(QStringLiteral("shake"),
                             {{QStringLiteral("amount"), 4.0},
                              {QStringLiteral("seed"), 5}})})));

        list.append(preset(QStringLiteral("speed.ramp"), QStringLiteral("Speed Ramp"),
                           QStringLiteral("speed"),
                           clipJson({}, {}, SpeedCurve::preset(QStringLiteral("speedRamp")))));
        list.append(preset(QStringLiteral("speed.slowMotion"), QStringLiteral("Slow Motion"),
                           QStringLiteral("speed"),
                           clipJson({}, {}, SpeedCurve::preset(QStringLiteral("slowMotion")))));
        list.append(preset(QStringLiteral("speed.dramatic"), QStringLiteral("Dramatic Slow"),
                           QStringLiteral("speed"),
                           clipJson({}, {},
                                    SpeedCurve::preset(QStringLiteral("dramaticSlowMotion")))));

        TransitionDef dissolve;
        dissolve.type = QStringLiteral("crossDissolve");
        dissolve.durationFrames = 12.0;
        list.append(preset(QStringLiteral("transition.dissolve"),
                           QStringLiteral("Smooth Dissolve"), QStringLiteral("transition"),
                           clipJson({}, {}, {}, {}, {}, dissolve, dissolve)));

        TransitionDef flash;
        flash.type = QStringLiteral("flashTransition");
        flash.durationFrames = 8.0;
        list.append(preset(QStringLiteral("transition.flash"), QStringLiteral("Flash"),
                           QStringLiteral("transition"),
                           clipJson({}, {}, {}, {}, {}, flash, flash)));

        TransitionDef whip;
        whip.type = QStringLiteral("slideLeft");
        whip.durationFrames = 10.0;
        list.append(preset(QStringLiteral("transition.whip"), QStringLiteral("Whip Pan"),
                           QStringLiteral("transition"),
                           clipJson({}, {}, {}, {}, {}, whip, whip)));

        // ---- Text templates ------------------------------------------------
        TextLayer minimal;
        minimal.enabled = true;
        minimal.text = QStringLiteral("Minimal subtitle");
        minimal.fontSize = 40;
        minimal.fontWeight = 500;
        minimal.positionY = 0.9;
        minimal.outlineEnabled = true;
        minimal.outlineWidth = 1.5;
        list.append(preset(QStringLiteral("text.minimalSubtitle"),
                           QStringLiteral("Minimal Subtitle"), QStringLiteral("text"),
                           clipJson({}, {}, {}, minimal)));

        TextLayer boldCaption;
        boldCaption.enabled = true;
        boldCaption.text = QStringLiteral("BOLD CAPTION");
        boldCaption.fontSize = 64;
        boldCaption.fontWeight = 900;
        boldCaption.color = Qt::white;
        boldCaption.backgroundColor = QColor(0, 0, 0, 220);
        boldCaption.backgroundOpacity = 0.9;
        boldCaption.padding = 18.0;
        boldCaption.positionY = 0.5;
        boldCaption.shadowEnabled = false;
        list.append(preset(QStringLiteral("text.boldCaption"),
                           QStringLiteral("Bold Social Caption"), QStringLiteral("text"),
                           clipJson({}, {}, {}, boldCaption)));

        TextLayer cinematic;
        cinematic.enabled = true;
        cinematic.text = QStringLiteral("CINEMATIC TITLE");
        cinematic.fontSize = 96;
        cinematic.fontWeight = 700;
        cinematic.letterSpacing = 8.0;
        cinematic.positionY = 0.5;
        cinematic.shadowEnabled = true;
        cinematic.shadowBlur = 18.0;
        list.append(preset(QStringLiteral("text.cinematicTitle"),
                           QStringLiteral("Cinematic Title"), QStringLiteral("text"),
                           clipJson({}, {}, {}, cinematic)));

        TextLayer modernLower;
        modernLower.enabled = true;
        modernLower.text = QStringLiteral("Name\nRole");
        modernLower.fontSize = 52;
        modernLower.fontWeight = 600;
        modernLower.alignment = QStringLiteral("left");
        modernLower.positionX = 0.08;
        modernLower.positionY = 0.8;
        modernLower.backgroundColor = QColor(20, 24, 32, 230);
        modernLower.backgroundOpacity = 0.9;
        modernLower.padding = 20.0;
        list.append(preset(QStringLiteral("text.modernLowerThird"),
                           QStringLiteral("Modern Lower Third"), QStringLiteral("text"),
                           clipJson({}, {}, {}, modernLower)));

        TextLayer gaming;
        gaming.enabled = true;
        gaming.text = QStringLiteral("CLUTCH!");
        gaming.fontSize = 82;
        gaming.fontWeight = 900;
        gaming.color = QColor(255, 214, 64);
        gaming.outlineEnabled = true;
        gaming.outlineColor = Qt::black;
        gaming.outlineWidth = 4.0;
        gaming.positionY = 0.72;
        list.append(preset(QStringLiteral("text.gamingCaption"),
                           QStringLiteral("Gaming Caption"), QStringLiteral("text"),
                           clipJson({}, {}, {}, gaming)));

        TextLayer highlight;
        highlight.enabled = true;
        highlight.text = QStringLiteral("HIGHLIGHT");
        highlight.fontSize = 58;
        highlight.fontWeight = 800;
        highlight.color = QColor(16, 18, 24);
        highlight.backgroundColor = QColor(255, 226, 110, 255);
        highlight.backgroundOpacity = 1.0;
        highlight.padding = 14.0;
        highlight.shadowEnabled = false;
        highlight.positionY = 0.5;
        list.append(preset(QStringLiteral("text.highlightedWord"),
                           QStringLiteral("Highlighted Word"), QStringLiteral("text"),
                           clipJson({}, {}, {}, highlight)));

        TextLayer neon;
        neon.enabled = true;
        neon.text = QStringLiteral("NEON");
        neon.fontSize = 92;
        neon.fontWeight = 800;
        neon.color = QColor(124, 249, 255);
        neon.letterSpacing = 4.0;
        neon.outlineEnabled = true;
        neon.outlineColor = QColor(8, 10, 22);
        neon.outlineWidth = 3.0;
        neon.shadowEnabled = true;
        neon.shadowColor = QColor(124, 249, 255, 210);
        neon.shadowBlur = 26.0;
        neon.positionY = 0.5;
        list.append(preset(QStringLiteral("text.neonTitle"), QStringLiteral("Neon Title"),
                           QStringLiteral("text"), clipJson({}, {}, {}, neon)));

        TextLayer quote;
        quote.enabled = true;
        quote.text = QStringLiteral("“A story worth telling.”");
        quote.fontSize = 54;
        quote.fontWeight = 500;
        quote.italic = true;
        quote.lineSpacing = 1.25;
        quote.shadowEnabled = true;
        quote.shadowBlur = 14.0;
        quote.positionY = 0.5;
        list.append(preset(QStringLiteral("text.quote"), QStringLiteral("Quote"),
                           QStringLiteral("text"), clipJson({}, {}, {}, quote)));

        TextLayer ticker;
        ticker.enabled = true;
        ticker.text = QStringLiteral("BREAKING NEWS · LIVE UPDATE");
        ticker.fontSize = 38;
        ticker.fontWeight = 700;
        ticker.alignment = QStringLiteral("left");
        ticker.positionX = 0.05;
        ticker.positionY = 0.93;
        ticker.backgroundColor = QColor(196, 22, 28, 235);
        ticker.backgroundOpacity = 0.95;
        ticker.padding = 14.0;
        ticker.shadowEnabled = false;
        list.append(preset(QStringLiteral("text.newsTicker"), QStringLiteral("News Ticker"),
                           QStringLiteral("text"), clipJson({}, {}, {}, ticker)));

        TextLayer chapter;
        chapter.enabled = true;
        chapter.text = QStringLiteral("CHAPTER 01");
        chapter.fontSize = 70;
        chapter.fontWeight = 300;
        chapter.letterSpacing = 14.0;
        chapter.positionY = 0.5;
        chapter.shadowEnabled = true;
        chapter.shadowBlur = 16.0;
        list.append(preset(QStringLiteral("text.chapter"), QStringLiteral("Chapter"),
                           QStringLiteral("text"), clipJson({}, {}, {}, chapter)));

        TextLayer credits;
        credits.enabled = true;
        credits.text = QStringLiteral("Directed by\nYour Name");
        credits.fontSize = 44;
        credits.fontWeight = 400;
        credits.lineSpacing = 1.4;
        credits.positionY = 0.5;
        credits.shadowEnabled = true;
        credits.shadowBlur = 12.0;
        list.append(preset(QStringLiteral("text.credits"), QStringLiteral("Credits"),
                           QStringLiteral("text"), clipJson({}, {}, {}, credits)));

        TextLayer animatedTitle;
        animatedTitle.enabled = true;
        animatedTitle.text = QStringLiteral("ANIMATED TITLE");
        animatedTitle.fontSize = 88;
        animatedTitle.fontWeight = 800;
        animatedTitle.letterSpacing = 4.0;
        animatedTitle.positionY = 0.5;
        QHash<QString, AnimatedValue> animatedTitleChannels;
        animatedTitleChannels.insert(QStringLiteral("text.opacity"),
                                     AnimatedValue{true, 1.0,
                                                   {key(0.0, 0.0, Interpolation::EaseOut),
                                                    key(12.0, 1.0, Interpolation::EaseOut)}});
        animatedTitleChannels.insert(QStringLiteral("text.scaleX"),
                                     AnimatedValue{true, 1.0,
                                                   {key(0.0, 1.15, Interpolation::EaseOut),
                                                    key(16.0, 1.0, Interpolation::EaseOut)}});
        animatedTitleChannels.insert(QStringLiteral("text.scaleY"),
                                     AnimatedValue{true, 1.0,
                                                   {key(0.0, 1.15, Interpolation::EaseOut),
                                                    key(16.0, 1.0, Interpolation::EaseOut)}});
        animatedTitleChannels.insert(QStringLiteral("text.letterSpacing"),
                                     AnimatedValue{true, 4.0,
                                                   {key(0.0, 18.0, Interpolation::EaseOut),
                                                    key(20.0, 4.0, Interpolation::EaseOut)}});
        list.append(preset(QStringLiteral("text.animatedTitle"),
                           QStringLiteral("Animated Title"), QStringLiteral("text"),
                           clipJson({}, {}, {}, animatedTitle, {}, {}, {},
                                    animatedTitleChannels)));

        // ---- Text animation presets ---------------------------------------
        const auto textAnimation = [&list](const QString &id, const QString &name,
                                           const QHash<QString, AnimatedValue> &channels) {
            list.append(preset(id, name, QStringLiteral("text-animation"),
                               clipJson({}, {}, {}, TextLayer{}, {}, {}, {}, channels)));
        };
        textAnimation(QStringLiteral("anim.textFadeIn"), QStringLiteral("Text Fade In"),
                      {{QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.0, Interpolation::EaseOut),
                                       key(12.0, 1.0, Interpolation::EaseOut)}}}});
        textAnimation(QStringLiteral("anim.textFadeOut"), QStringLiteral("Text Fade Out"),
                      {{QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(12.0, 0.0, Interpolation::EaseIn)}}}});
        textAnimation(QStringLiteral("anim.textPopIn"), QStringLiteral("Text Pop In"),
                      {{QStringLiteral("text.scaleX"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.6, Interpolation::EaseOut),
                                       key(10.0, 1.0, Interpolation::EaseOut)}}},
                       {QStringLiteral("text.scaleY"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.6, Interpolation::EaseOut),
                                       key(10.0, 1.0, Interpolation::EaseOut)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.0, Interpolation::EaseOut),
                                       key(8.0, 1.0, Interpolation::EaseOut)}}}});
        textAnimation(QStringLiteral("anim.textPopOut"), QStringLiteral("Text Pop Out"),
                      {{QStringLiteral("text.scaleX"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(10.0, 0.6, Interpolation::EaseIn)}}},
                       {QStringLiteral("text.scaleY"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(10.0, 0.6, Interpolation::EaseIn)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(8.0, 0.0, Interpolation::EaseIn)}}}});
        textAnimation(QStringLiteral("anim.textSlideIn"), QStringLiteral("Text Slide In"),
                      {{QStringLiteral("text.positionX"),
                        AnimatedValue{true, 0.5,
                                      {key(0.0, 0.22, Interpolation::EaseOut),
                                       key(14.0, 0.5, Interpolation::EaseOut)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.0, Interpolation::EaseOut),
                                       key(8.0, 1.0, Interpolation::EaseOut)}}}});
        textAnimation(QStringLiteral("anim.textSlideOut"), QStringLiteral("Text Slide Out"),
                      {{QStringLiteral("text.positionX"),
                        AnimatedValue{true, 0.5,
                                      {key(0.0, 0.5, Interpolation::EaseIn),
                                       key(14.0, 0.78, Interpolation::EaseIn)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(10.0, 0.0, Interpolation::EaseIn)}}}});
        textAnimation(QStringLiteral("anim.textZoomIn"), QStringLiteral("Text Zoom In"),
                      {{QStringLiteral("text.scaleX"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.82, Interpolation::EaseOut),
                                       key(16.0, 1.0, Interpolation::EaseOut)}}},
                       {QStringLiteral("text.scaleY"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.82, Interpolation::EaseOut),
                                       key(16.0, 1.0, Interpolation::EaseOut)}}}});
        textAnimation(QStringLiteral("anim.textZoomOut"), QStringLiteral("Text Zoom Out"),
                      {{QStringLiteral("text.scaleX"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(16.0, 0.86, Interpolation::EaseIn)}}},
                       {QStringLiteral("text.scaleY"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 1.0, Interpolation::EaseIn),
                                       key(16.0, 0.86, Interpolation::EaseIn)}}}});
        textAnimation(QStringLiteral("anim.textTrackingReveal"),
                      QStringLiteral("Tracking Reveal"),
                      {{QStringLiteral("text.letterSpacing"),
                        AnimatedValue{true, 0.0,
                                      {key(0.0, 32.0, Interpolation::EaseOut),
                                       key(20.0, 0.0, Interpolation::EaseOut)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.0, Interpolation::EaseOut),
                                       key(8.0, 1.0, Interpolation::EaseOut)}}}});
        textAnimation(QStringLiteral("anim.textBounceIn"), QStringLiteral("Text Bounce In"),
                      {{QStringLiteral("text.positionY"),
                        AnimatedValue{true, 0.85,
                                      {key(0.0, 1.12, Interpolation::EaseOut),
                                       key(10.0, 0.8, Interpolation::EaseOut),
                                       key(16.0, 0.88, Interpolation::EaseInOut),
                                       key(22.0, 0.85, Interpolation::EaseInOut)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.0, Interpolation::EaseOut),
                                       key(6.0, 1.0, Interpolation::EaseOut)}}}});
        textAnimation(QStringLiteral("anim.textShake"), QStringLiteral("Text Shake"),
                      {{QStringLiteral("text.positionX"),
                        AnimatedValue{true, 0.5,
                                      {key(0.0, 0.5, Interpolation::Linear),
                                       key(2.0, 0.485, Interpolation::Linear),
                                       key(4.0, 0.515, Interpolation::Linear),
                                       key(6.0, 0.49, Interpolation::Linear),
                                       key(8.0, 0.5, Interpolation::Linear)}}}});
        textAnimation(QStringLiteral("anim.textBlurReveal"),
                      QStringLiteral("Blur Reveal"),
                      {{QStringLiteral("text.blur"),
                        AnimatedValue{true, 0.0,
                                      {key(0.0, 24.0, Interpolation::EaseOut),
                                       key(18.0, 0.0, Interpolation::EaseOut)}}},
                       {QStringLiteral("text.opacity"),
                        AnimatedValue{true, 1.0,
                                      {key(0.0, 0.25, Interpolation::EaseOut),
                                       key(12.0, 1.0, Interpolation::EaseOut)}}}});

        return list;
    }();
    return presets;
}

QString CreativePresets::userPresetDirectory()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                         + QStringLiteral("/creative-presets");
    QDir().mkpath(path);
    return path;
}

QVector<CreativePreset> CreativePresets::userPresets()
{
    QVector<CreativePreset> list;
    const QDir dir(userPresetDirectory());
    const QFileInfoList files =
        dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QFileInfo &info : files) {
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            continue;
        }
        QJsonObject json = document.object();
        const int version = json.value(QStringLiteral("presetFormatVersion")).toInt(1);
        if (version > kPresetFormatVersion) {
            continue;
        }
        QJsonObject payload = json.value(QStringLiteral("payload")).toObject();
        // A file containing a bare creative document is still accepted; this is
        // what users get when they export a clip's creative state by hand.
        if (payload.isEmpty()) {
            payload = json;
            payload.remove(QStringLiteral("name"));
            payload.remove(QStringLiteral("category"));
            payload.remove(QStringLiteral("id"));
            payload.remove(QStringLiteral("presetFormatVersion"));
        }
        CreativePreset preset;
        preset.id = json.value(QStringLiteral("id")).toString();
        if (preset.id.isEmpty()) {
            preset.id = QStringLiteral("user.") + info.completeBaseName();
        }
        preset.name = json.value(QStringLiteral("name")).toString(info.completeBaseName());
        preset.category = json.value(QStringLiteral("category")).toString(
            QStringLiteral("custom"));
        preset.builtIn = false;
        preset.payload = payload;
        list.append(preset);
    }
    return list;
}

QVector<CreativePreset> CreativePresets::all()
{
    QVector<CreativePreset> list = builtIn();
    list.append(userPresets());
    return list;
}

const CreativePreset *CreativePresets::find(const QString &presetId)
{
    for (const CreativePreset &entry : builtIn()) {
        if (entry.id == presetId) {
            return &entry;
        }
    }
    static QVector<CreativePreset> userCache;
    userCache = userPresets();
    for (const CreativePreset &entry : userCache) {
        if (entry.id == presetId) {
            return &entry;
        }
    }
    return nullptr;
}

bool CreativePresets::saveUserPreset(const QString &name, const QString &category,
                                     const QJsonObject &payload, QString *error,
                                     QString *createdId)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        if (error) {
            *error = QStringLiteral("The preset needs a name.");
        }
        return false;
    }
    if (!payload.contains(QStringLiteral("effects"))
        && !payload.contains(QStringLiteral("text"))
        && !payload.contains(QStringLiteral("speed"))
        && !payload.contains(QStringLiteral("transform"))
        && !payload.contains(QStringLiteral("mask"))
        && !payload.contains(QStringLiteral("transitionIn"))) {
        if (error) {
            *error = QStringLiteral("There is no creative data to save.");
        }
        return false;
    }
    CreativePreset preset;
    preset.id = QStringLiteral("user.")
                + QUuid::createUuid().toString(QUuid::WithoutBraces);
    preset.name = trimmed;
    preset.category = category.trimmed().isEmpty() ? QStringLiteral("custom")
                                                   : category.trimmed();
    preset.builtIn = false;
    preset.payload = payload;

    QJsonObject json = preset.toJson();
    json.insert(QStringLiteral("presetFormatVersion"), kPresetFormatVersion);
    QSaveFile file(userPresetDirectory() + QLatin1Char('/') + preset.id
                   + QStringLiteral(".json"));
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("The preset file could not be written.");
        }
        return false;
    }
    file.write(QJsonDocument(json).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("The preset file could not be saved.");
        }
        return false;
    }
    if (createdId) {
        *createdId = preset.id;
    }
    return true;
}

bool CreativePresets::deleteUserPreset(const QString &presetId, QString *error)
{
    if (!presetId.startsWith(QLatin1String("user."))) {
        if (error) {
            *error = QStringLiteral("Built-in presets cannot be deleted.");
        }
        return false;
    }
    const QString path = userPresetDirectory() + QLatin1Char('/') + presetId
                         + QStringLiteral(".json");
    if (!QFile::exists(path)) {
        if (error) {
            *error = QStringLiteral("The user preset no longer exists.");
        }
        return false;
    }
    if (!QFile::remove(path)) {
        if (error) {
            *error = QStringLiteral("The preset file could not be removed.");
        }
        return false;
    }
    return true;
}

bool CreativePresets::exportPreset(const QString &presetId, const QString &filePath,
                                   QString *error)
{
    const CreativePreset *preset = find(presetId);
    if (!preset) {
        if (error) {
            *error = QStringLiteral("Unknown preset.");
        }
        return false;
    }
    QJsonObject json = preset->toJson();
    json.insert(QStringLiteral("presetFormatVersion"), kPresetFormatVersion);
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("The export file could not be written.");
        }
        return false;
    }
    file.write(QJsonDocument(json).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("The preset could not be exported.");
        }
        return false;
    }
    return true;
}

bool CreativePresets::importPreset(const QString &filePath, QString *error,
                                   QString *createdId)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("The preset file could not be read.");
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = QStringLiteral("The preset file is not valid JSON.");
        }
        return false;
    }
    const QJsonObject json = document.object();
    if (json.value(QStringLiteral("presetFormatVersion")).toInt(0) > kPresetFormatVersion) {
        if (error) {
            *error = QStringLiteral("This preset was created by a newer Veyra version.");
        }
        return false;
    }
    QJsonObject payload = json.value(QStringLiteral("payload")).toObject();
    if (payload.isEmpty()) {
        payload = json;
        payload.remove(QStringLiteral("id"));
        payload.remove(QStringLiteral("name"));
        payload.remove(QStringLiteral("category"));
        payload.remove(QStringLiteral("builtIn"));
        payload.remove(QStringLiteral("presetFormatVersion"));
    }
    const QString name = json.value(QStringLiteral("name")).toString(
        QFileInfo(filePath).completeBaseName());
    const QString category = json.value(QStringLiteral("category")).toString(
        QStringLiteral("custom"));
    return saveUserPreset(name, category, payload, error, createdId);
}

void CreativePresets::apply(CreativeClip &creative, const CreativePreset &preset)
{
    const CreativeClip overlay = CreativeClip::fromJson(preset.payload);
    for (const EffectInstance &instance : overlay.effects) {
        bool replaced = false;
        for (int i = 0; i < creative.effects.size(); ++i) {
            if (creative.effects.at(i).effectId == instance.effectId) {
                creative.effects[i] = instance;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            creative.effects.append(instance);
        }
    }
    if (overlay.transform.enabled) {
        creative.transform = overlay.transform;
    }
    if (overlay.speed.enabled) {
        creative.speed = overlay.speed;
    }
    if (overlay.text.enabled) {
        creative.text = overlay.text;
    }
    if (overlay.mask.enabled) {
        creative.mask = overlay.mask;
    }
    if (!overlay.transitionIn.type.isEmpty()) {
        creative.transitionIn = overlay.transitionIn;
    }
    if (!overlay.transitionOut.type.isEmpty()) {
        creative.transitionOut = overlay.transitionOut;
    }
    for (auto it = overlay.animations.constBegin(); it != overlay.animations.constEnd(); ++it) {
        creative.animations.insert(it.key(), it.value());
    }
}

} // namespace Veyra
