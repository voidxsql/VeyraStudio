#include "EffectRegistry.h"

#include <QJsonObject>
#include <QUuid>
#include <QVariantMap>

namespace Veyra {

EffectParameterDef floatParameter(const QString &id, const QString &label,
                                  const QString &description, double minimum, double maximum,
                                  double defaultValue, double step)
{
    EffectParameterDef parameter;
    parameter.id = id;
    parameter.label = label;
    parameter.description = description;
    parameter.type = QStringLiteral("float");
    parameter.minimum = minimum;
    parameter.maximum = maximum;
    parameter.defaultValue = defaultValue;
    parameter.step = step;
    return parameter;
}

EffectParameterDef intParameter(const QString &id, const QString &label,
                                const QString &description, int minimum, int maximum,
                                int defaultValue)
{
    EffectParameterDef parameter;
    parameter.id = id;
    parameter.label = label;
    parameter.description = description;
    parameter.type = QStringLiteral("int");
    parameter.minimum = minimum;
    parameter.maximum = maximum;
    parameter.defaultValue = defaultValue;
    parameter.step = 1.0;
    return parameter;
}

EffectParameterDef boolParameter(const QString &id, const QString &label,
                                 const QString &description, bool defaultValue)
{
    EffectParameterDef parameter;
    parameter.id = id;
    parameter.label = label;
    parameter.description = description;
    parameter.type = QStringLiteral("bool");
    parameter.defaultValue = defaultValue ? 1.0 : 0.0;
    return parameter;
}

EffectParameterDef colorParameter(const QString &id, const QString &label,
                                  const QString &description, const QColor &defaultValue)
{
    EffectParameterDef parameter;
    parameter.id = id;
    parameter.label = label;
    parameter.description = description;
    parameter.type = QStringLiteral("color");
    parameter.defaultText = defaultValue.name(QColor::HexArgb);
    return parameter;
}

EffectParameterDef enumParameter(const QString &id, const QString &label,
                                 const QString &description, const QStringList &options,
                                 const QString &defaultValue)
{
    EffectParameterDef parameter;
    parameter.id = id;
    parameter.label = label;
    parameter.description = description;
    parameter.type = QStringLiteral("enum");
    parameter.options = options;
    parameter.defaultText = defaultValue;
    return parameter;
}

EffectParameterDef pointParameter(const QString &id, const QString &label,
                                  const QString &description, double defaultX, double defaultY)
{
    EffectParameterDef parameter;
    parameter.id = id;
    parameter.label = label;
    parameter.description = description;
    parameter.type = QStringLiteral("point");
    parameter.defaultValue = defaultX;
    parameter.defaultText = QString::number(defaultY);
    return parameter;
}

namespace {

EffectDefinition makeEffect(const QString &id, const QString &name, const QString &category,
                            const QString &description,
                            const QVector<EffectParameterDef> &parameters)
{
    EffectDefinition definition;
    definition.id = id;
    definition.name = name;
    definition.category = category;
    definition.description = description;
    definition.parameters = parameters;
    return definition;
}

QVector<EffectDefinition> buildEffects()
{
    using P = QVector<EffectParameterDef>;
    const QString colorCategory = QStringLiteral("Color");
    const QString blurCategory = QStringLiteral("Blur & Focus");
    const QString distortionCategory = QStringLiteral("Distortion & Glitch");
    const QString cinematicCategory = QStringLiteral("Cinematic");

    QVector<EffectDefinition> list;

    // ---- Color correction -------------------------------------------------
    list.append(makeEffect(
        QStringLiteral("brightness"), QStringLiteral("Brightness"), colorCategory,
        QStringLiteral("Lifts or lowers every pixel's luminance."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Negative darkens, positive brightens."), -1.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("contrast"), QStringLiteral("Contrast"), colorCategory,
        QStringLiteral("Expands or compresses the distance from mid-grey."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Negative flattens, positive increases contrast."), -1.0,
                         1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("saturation"), QStringLiteral("Saturation"), colorCategory,
        QStringLiteral("Scales colour intensity against luminance."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("0 is greyscale, 1 is unchanged, above 1 is vivid."),
                         0.0, 3.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("exposure"), QStringLiteral("Exposure"), colorCategory,
        QStringLiteral("Multiplies light by a photographic stop value."),
        P{floatParameter(QStringLiteral("stops"), QStringLiteral("Stops"),
                         QStringLiteral("One stop doubles the light; -1 halves it."), -4.0, 4.0,
                         0.0, 0.05)}));
    list.append(makeEffect(
        QStringLiteral("gamma"), QStringLiteral("Gamma"), colorCategory,
        QStringLiteral("Changes midtone response without moving black or white."),
        P{floatParameter(QStringLiteral("value"), QStringLiteral("Gamma"),
                         QStringLiteral("Below 1 brightens midtones, above 1 darkens them."), 0.1,
                         4.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("temperature"), QStringLiteral("Temperature"), colorCategory,
        QStringLiteral("Warms or cools the image along the blue-orange axis."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Negative cools, positive warms."), -1.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("tint"), QStringLiteral("Tint"), colorCategory,
        QStringLiteral("Shifts colour along the green-magenta axis."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Negative adds green, positive adds magenta."), -1.0, 1.0,
                         0.0)}));
    list.append(makeEffect(
        QStringLiteral("highlights"), QStringLiteral("Highlights"), colorCategory,
        QStringLiteral("Recovers or boosts the brightest regions."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Negative recovers highlights, positive lifts them."),
                         -1.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("shadows"), QStringLiteral("Shadows"), colorCategory,
        QStringLiteral("Opens or deepens the darkest regions."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Positive lifts shadows, negative crushes them."), -1.0,
                         1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("vibrance"), QStringLiteral("Vibrance"), colorCategory,
        QStringLiteral("Boosts muted colours while protecting skin tones."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("A gentler alternative to saturation."), -1.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("hue"), QStringLiteral("Hue"), colorCategory,
        QStringLiteral("Rotates every hue around the colour wheel."),
        P{floatParameter(QStringLiteral("degrees"), QStringLiteral("Degrees"),
                         QStringLiteral("0 is unchanged; 180 is the opposite hue."), -180.0, 180.0,
                         0.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("colorBalance"), QStringLiteral("Color Balance"), colorCategory,
        QStringLiteral("Adds or removes red, green, and blue independently."),
        P{floatParameter(QStringLiteral("red"), QStringLiteral("Red"), QStringLiteral("Red bias."),
                         -1.0, 1.0, 0.0),
          floatParameter(QStringLiteral("green"), QStringLiteral("Green"),
                         QStringLiteral("Green bias."), -1.0, 1.0, 0.0),
          floatParameter(QStringLiteral("blue"), QStringLiteral("Blue"),
                         QStringLiteral("Blue bias."), -1.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("rgb"), QStringLiteral("RGB Channels"), colorCategory,
        QStringLiteral("Multiplies each colour channel independently."),
        P{floatParameter(QStringLiteral("red"), QStringLiteral("Red"), QStringLiteral("Red gain."),
                         0.0, 2.0, 1.0),
          floatParameter(QStringLiteral("green"), QStringLiteral("Green"),
                         QStringLiteral("Green gain."), 0.0, 2.0, 1.0),
          floatParameter(QStringLiteral("blue"), QStringLiteral("Blue"),
                         QStringLiteral("Blue gain."), 0.0, 2.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("whiteBalance"), QStringLiteral("White Balance"), colorCategory,
        QStringLiteral("A combined temperature and tint correction."),
        P{floatParameter(QStringLiteral("temperature"), QStringLiteral("Temperature"),
                         QStringLiteral("Blue-orange correction."), -1.0, 1.0, 0.0),
          floatParameter(QStringLiteral("tint"), QStringLiteral("Tint"),
                         QStringLiteral("Green-magenta correction."), -1.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("fade"), QStringLiteral("Fade"), colorCategory,
        QStringLiteral("Lifts the blacks to create a washed, filmic look."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("0 is untouched, 1 is heavily faded."), 0.0, 1.0, 0.0)}));
    list.append(makeEffect(
        QStringLiteral("blackLevel"), QStringLiteral("Black Level"), colorCategory,
        QStringLiteral("Raises or lowers the black point."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("0 keeps blacks, higher values crush them."), 0.0, 0.5,
                         0.0)}));
    list.append(makeEffect(
        QStringLiteral("whiteLevel"), QStringLiteral("White Level"), colorCategory,
        QStringLiteral("Sets the white point for the image."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("1 is unchanged; lower values clip highlights sooner."),
                         0.2, 1.0, 1.0)}));

    // ---- Blur and focus ---------------------------------------------------
    list.append(makeEffect(
        QStringLiteral("gaussianBlur"), QStringLiteral("Gaussian Blur"), blurCategory,
        QStringLiteral("Separable Gaussian blur with a true radius."),
        P{floatParameter(QStringLiteral("radius"), QStringLiteral("Radius"),
                         QStringLiteral("Blur radius in pixels."), 0.0, 64.0, 8.0, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("boxBlur"), QStringLiteral("Box Blur"), blurCategory,
        QStringLiteral("Fast uniform box blur."),
        P{intParameter(QStringLiteral("radius"), QStringLiteral("Radius"),
                       QStringLiteral("Box radius in pixels."), 0, 64, 8)}));
    list.append(makeEffect(
        QStringLiteral("directionalBlur"), QStringLiteral("Directional Blur"), blurCategory,
        QStringLiteral("Smears pixels along a chosen angle."),
        P{floatParameter(QStringLiteral("distance"), QStringLiteral("Distance"),
                         QStringLiteral("Smear length in pixels."), 0.0, 64.0, 8.0, 0.5),
          floatParameter(QStringLiteral("angle"), QStringLiteral("Angle"),
                         QStringLiteral("Direction in degrees."), 0.0, 360.0, 0.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("zoomBlur"), QStringLiteral("Zoom Blur"), blurCategory,
        QStringLiteral("Radial smear that suggests a camera zoom."),
        P{floatParameter(QStringLiteral("strength"), QStringLiteral("Strength"),
                         QStringLiteral("Zoom smear strength."), 0.0, 64.0, 8.0, 0.5),
          pointParameter(QStringLiteral("center"), QStringLiteral("Center"),
                         QStringLiteral("Normalized zoom origin."), 0.5, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("motionBlur"), QStringLiteral("Motion Blur"), blurCategory,
        QStringLiteral("Directional shutter blur with an adjustable angle."),
        P{floatParameter(QStringLiteral("distance"), QStringLiteral("Distance"),
                         QStringLiteral("Shutter smear length in pixels."), 0.0, 64.0, 8.0, 0.5),
          floatParameter(QStringLiteral("angle"), QStringLiteral("Angle"),
                         QStringLiteral("Shutter direction in degrees."), 0.0, 360.0, 0.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("radialBlur"), QStringLiteral("Radial Blur"), blurCategory,
        QStringLiteral("Blur that increases toward the frame edges."),
        P{floatParameter(QStringLiteral("strength"), QStringLiteral("Strength"),
                         QStringLiteral("Radial blur strength."), 0.0, 64.0, 8.0, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("sharpen"), QStringLiteral("Sharpen"), blurCategory,
        QStringLiteral("Unsharp convolution that restores edge detail."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Edge enhancement strength."), 0.0, 3.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("softFocus"), QStringLiteral("Soft Focus"), blurCategory,
        QStringLiteral("Blends a blurred copy over the sharp image for a dreamy look."),
        P{floatParameter(QStringLiteral("radius"), QStringLiteral("Radius"),
                         QStringLiteral("Blur radius of the soft copy."), 1.0, 64.0, 16.0, 0.5),
          floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Mix of the soft copy."), 0.0, 1.0, 0.5)}));

    // ---- Distortion and glitch -------------------------------------------
    list.append(makeEffect(
        QStringLiteral("chromaticAberration"), QStringLiteral("Chromatic Aberration"),
        distortionCategory,
        QStringLiteral("Offsets red and blue channels to imitate lens dispersion."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Channel offset in pixels."), 0.0, 20.0, 2.0, 0.1)}));
    list.append(makeEffect(
        QStringLiteral("rgbSplit"), QStringLiteral("RGB Split"), distortionCategory,
        QStringLiteral("Splits the colour channels along an angle."),
        P{floatParameter(QStringLiteral("distance"), QStringLiteral("Distance"),
                         QStringLiteral("Split distance in pixels."), 0.0, 64.0, 8.0, 0.5),
          floatParameter(QStringLiteral("angle"), QStringLiteral("Angle"),
                         QStringLiteral("Split direction in degrees."), 0.0, 360.0, 0.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("rgbDisplacement"), QStringLiteral("RGB Displacement"),
        distortionCategory,
        QStringLiteral("Randomly displaces colour channels for a broken-signal look."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Maximum displacement in pixels."), 0.0, 64.0, 8.0, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("digitalGlitch"), QStringLiteral("Digital Glitch"), distortionCategory,
        QStringLiteral("Slices rows, shifts them, and adds block corruption."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Glitch intensity."), 0.0, 1.0, 0.4),
          intParameter(QStringLiteral("seed"), QStringLiteral("Seed"),
                       QStringLiteral("Changes the random pattern."), 0, 9999, 7)}));
    list.append(makeEffect(
        QStringLiteral("horizontalDisplacement"), QStringLiteral("Horizontal Displacement"),
        distortionCategory,
        QStringLiteral("Offsets scanlines horizontally like a damaged tape."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Maximum scanline shift in pixels."), 0.0, 100.0, 10.0,
                         0.5)}));
    list.append(makeEffect(
        QStringLiteral("pixelate"), QStringLiteral("Pixelate"), distortionCategory,
        QStringLiteral("Averages blocks to create a mosaic."),
        P{intParameter(QStringLiteral("size"), QStringLiteral("Block Size"),
                       QStringLiteral("Pixel block size."), 1, 64, 8)}));
    list.append(makeEffect(
        QStringLiteral("wave"), QStringLiteral("Wave Distortion"), distortionCategory,
        QStringLiteral("Sinusoidal horizontal and vertical displacement."),
        P{floatParameter(QStringLiteral("amplitude"), QStringLiteral("Amplitude"),
                         QStringLiteral("Wave height in pixels."), 0.0, 100.0, 10.0, 0.5),
          floatParameter(QStringLiteral("frequency"), QStringLiteral("Frequency"),
                         QStringLiteral("Waves across the frame."), 0.1, 20.0, 3.0, 0.1),
          floatParameter(QStringLiteral("phase"), QStringLiteral("Phase"),
                         QStringLiteral("Wave phase offset."), 0.0, 360.0, 0.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("lensDistortion"), QStringLiteral("Lens Distortion"), distortionCategory,
        QStringLiteral("Barrel or pincushion lens warp."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Negative pinches, positive bulges."), -1.0, 1.0, 0.2)}));
    list.append(makeEffect(
        QStringLiteral("shake"), QStringLiteral("Camera Shake"), distortionCategory,
        QStringLiteral("Random sub-pixel frame displacement."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Maximum shake in pixels."), 0.0, 64.0, 8.0, 0.5),
          intParameter(QStringLiteral("seed"), QStringLiteral("Seed"),
                       QStringLiteral("Changes the random pattern."), 0, 9999, 3)}));

    // ---- Cinematic and atmospheric ---------------------------------------
    list.append(makeEffect(
        QStringLiteral("vignette"), QStringLiteral("Vignette"), cinematicCategory,
        QStringLiteral("Darkens the frame corners."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Corner darkening strength."), 0.0, 1.0, 0.4),
          floatParameter(QStringLiteral("softness"), QStringLiteral("Softness"),
                         QStringLiteral("Transition width of the falloff."), 0.0, 1.0, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("filmGrain"), QStringLiteral("Film Grain"), cinematicCategory,
        QStringLiteral("Adds luminance grain with a stable seed."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Grain strength."), 0.0, 1.0, 0.2),
          intParameter(QStringLiteral("seed"), QStringLiteral("Seed"),
                       QStringLiteral("Grain pattern seed."), 0, 9999, 11)}));
    list.append(makeEffect(
        QStringLiteral("noise"), QStringLiteral("Noise"), cinematicCategory,
        QStringLiteral("Adds monochrome random noise."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Noise strength."), 0.0, 1.0, 0.2),
          intParameter(QStringLiteral("seed"), QStringLiteral("Seed"),
                       QStringLiteral("Noise pattern seed."), 0, 9999, 5)}));
    list.append(makeEffect(
        QStringLiteral("glow"), QStringLiteral("Glow"), cinematicCategory,
        QStringLiteral("Blooms bright pixels with a coloured halo."),
        P{floatParameter(QStringLiteral("threshold"), QStringLiteral("Threshold"),
                         QStringLiteral("Brightness above which pixels glow."), 0.0, 1.0, 0.6),
          floatParameter(QStringLiteral("radius"), QStringLiteral("Radius"),
                         QStringLiteral("Glow blur radius."), 1.0, 64.0, 16.0, 0.5),
          floatParameter(QStringLiteral("intensity"), QStringLiteral("Intensity"),
                         QStringLiteral("Glow mix."), 0.0, 2.0, 0.6)}));
    list.append(makeEffect(
        QStringLiteral("bloom"), QStringLiteral("Bloom"), cinematicCategory,
        QStringLiteral("A bright, wide highlight bleed."),
        P{floatParameter(QStringLiteral("threshold"), QStringLiteral("Threshold"),
                         QStringLiteral("Highlight threshold."), 0.0, 1.0, 0.7),
          floatParameter(QStringLiteral("radius"), QStringLiteral("Radius"),
                         QStringLiteral("Bloom radius."), 1.0, 96.0, 24.0, 0.5),
          floatParameter(QStringLiteral("intensity"), QStringLiteral("Intensity"),
                         QStringLiteral("Bloom mix."), 0.0, 2.0, 0.7)}));
    list.append(makeEffect(
        QStringLiteral("lightLeak"), QStringLiteral("Light Leak"), cinematicCategory,
        QStringLiteral("Adds a soft coloured flare from one corner."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Leak opacity."), 0.0, 1.0, 0.4),
          colorParameter(QStringLiteral("color"), QStringLiteral("Color"),
                         QStringLiteral("Leak colour."), QColor(255, 140, 40))}));
    list.append(makeEffect(
        QStringLiteral("flash"), QStringLiteral("Flash"), cinematicCategory,
        QStringLiteral("Washes the frame toward a colour."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Flash strength."), 0.0, 1.0, 0.5),
          colorParameter(QStringLiteral("color"), QStringLiteral("Color"),
                         QStringLiteral("Flash colour."), QColor(255, 255, 255))}));
    list.append(makeEffect(
        QStringLiteral("vhs"), QStringLiteral("VHS"), cinematicCategory,
        QStringLiteral("Tape wobble, colour bleed, scanlines, and noise."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Overall VHS intensity."), 0.0, 1.0, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("retroFilm"), QStringLiteral("Retro Film"), cinematicCategory,
        QStringLiteral("Warm faded tones, grain, and a soft vignette."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Overall retro intensity."), 0.0, 1.0, 0.5)}));
    list.append(makeEffect(
        QStringLiteral("filmDamage"), QStringLiteral("Film Damage"), cinematicCategory,
        QStringLiteral("Scratches, dust, and gate weave."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Damage intensity."), 0.0, 1.0, 0.3),
          intParameter(QStringLiteral("seed"), QStringLiteral("Seed"),
                       QStringLiteral("Damage pattern seed."), 0, 9999, 17)}));
    list.append(makeEffect(
        QStringLiteral("invert"), QStringLiteral("Invert"), cinematicCategory,
        QStringLiteral("Inverts the image colours."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("0 keeps colours, 1 fully inverts."), 0.0, 1.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("posterize"), QStringLiteral("Posterize"), cinematicCategory,
        QStringLiteral("Quantizes each channel to a small number of levels."),
        P{intParameter(QStringLiteral("levels"), QStringLiteral("Levels"),
                       QStringLiteral("Colour levels per channel."), 2, 32, 6)}));
    list.append(makeEffect(
        QStringLiteral("edgeDetect"), QStringLiteral("Edge Detect"), cinematicCategory,
        QStringLiteral("Sobel edge magnitude."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Edge overlay strength."), 0.0, 1.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("outline"), QStringLiteral("Outline"), cinematicCategory,
        QStringLiteral("Draws a bright outline around detected edges."),
        P{intParameter(QStringLiteral("thickness"), QStringLiteral("Thickness"),
                       QStringLiteral("Outline radius in pixels."), 1, 8, 1),
          floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Outline opacity."), 0.0, 1.0, 1.0)}));

    // ---- Stylise and quick looks -----------------------------------------
    list.append(makeEffect(
        QStringLiteral("grayscale"), QStringLiteral("Grayscale"), colorCategory,
        QStringLiteral("Removes colour and keeps luminance."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("0 keeps colour, 1 is fully greyscale."), 0.0, 1.0,
                         1.0)}));
    list.append(makeEffect(
        QStringLiteral("sepia"), QStringLiteral("Sepia"), colorCategory,
        QStringLiteral("Applies a warm vintage brown tone."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Sepia mix."), 0.0, 1.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("threshold"), QStringLiteral("Threshold"), colorCategory,
        QStringLiteral("Cuts the image to pure black and white at a brightness level."),
        P{floatParameter(QStringLiteral("level"), QStringLiteral("Level"),
                         QStringLiteral("Brightness cutoff."), 0.0, 1.0, 0.5, 0.01)}));
    list.append(makeEffect(
        QStringLiteral("duotone"), QStringLiteral("Duotone"), cinematicCategory,
        QStringLiteral("Maps shadows and highlights onto two chosen colours."),
        P{colorParameter(QStringLiteral("shadow"), QStringLiteral("Shadow Color"),
                         QStringLiteral("Colour used for dark pixels."), QColor(27, 16, 53)),
          colorParameter(QStringLiteral("highlight"), QStringLiteral("Highlight Color"),
                         QStringLiteral("Colour used for bright pixels."), QColor(255, 184, 107)),
          floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Duotone mix."), 0.0, 1.0, 1.0)}));
    list.append(makeEffect(
        QStringLiteral("scanlines"), QStringLiteral("Scanlines"), cinematicCategory,
        QStringLiteral("Overlays subtle CRT scanlines."),
        P{floatParameter(QStringLiteral("amount"), QStringLiteral("Amount"),
                         QStringLiteral("Scanline darkness."), 0.0, 1.0, 0.35),
          intParameter(QStringLiteral("spacing"), QStringLiteral("Spacing"),
                       QStringLiteral("Pixels between scanlines."), 2, 16, 4)}));
    list.append(makeEffect(
        QStringLiteral("mirror"), QStringLiteral("Mirror"), distortionCategory,
        QStringLiteral("Mirrors the frame horizontally, vertically, or both."),
        P{intParameter(QStringLiteral("mode"), QStringLiteral("Mode"),
                       QStringLiteral("0 horizontal, 1 vertical, 2 quad."), 0, 2, 0)}));
    list.append(makeEffect(
        QStringLiteral("swirl"), QStringLiteral("Swirl"), distortionCategory,
        QStringLiteral("Twists pixels around the centre of the frame."),
        P{floatParameter(QStringLiteral("strength"), QStringLiteral("Strength"),
                         QStringLiteral("Rotation in degrees at the centre."), -360.0, 360.0,
                         90.0, 1.0),
          floatParameter(QStringLiteral("radius"), QStringLiteral("Radius"),
                         QStringLiteral("Normalized swirl radius."), 0.05, 1.0, 0.5,
                         0.01)}));

    return list;
}

} // namespace

const QVector<EffectDefinition> &EffectRegistry::effects()
{
    static const QVector<EffectDefinition> registry = buildEffects();
    return registry;
}

const EffectDefinition *EffectRegistry::find(const QString &effectId)
{
    for (const EffectDefinition &definition : effects()) {
        if (definition.id == effectId) {
            return &definition;
        }
    }
    return nullptr;
}

QStringList EffectRegistry::categories()
{
    QStringList result;
    for (const EffectDefinition &definition : effects()) {
        if (!result.contains(definition.category)) {
            result.append(definition.category);
        }
    }
    return result;
}

QVector<EffectDefinition> EffectRegistry::byCategory(const QString &category)
{
    QVector<EffectDefinition> result;
    for (const EffectDefinition &definition : effects()) {
        if (definition.category == category) {
            result.append(definition);
        }
    }
    return result;
}

QVariantList EffectRegistry::catalog()
{
    QVariantList result;
    for (const EffectDefinition &definition : effects()) {
        QVariantMap effect;
        effect.insert(QStringLiteral("id"), definition.id);
        effect.insert(QStringLiteral("name"), definition.name);
        effect.insert(QStringLiteral("description"), definition.description);
        effect.insert(QStringLiteral("category"), definition.category);
        QVariantList parameters;
        for (const EffectParameterDef &parameter : definition.parameters) {
            QVariantMap map;
            map.insert(QStringLiteral("id"), parameter.id);
            map.insert(QStringLiteral("label"), parameter.label);
            map.insert(QStringLiteral("description"), parameter.description);
            map.insert(QStringLiteral("type"), parameter.type);
            map.insert(QStringLiteral("minimum"), parameter.minimum);
            map.insert(QStringLiteral("maximum"), parameter.maximum);
            map.insert(QStringLiteral("step"), parameter.step);
            map.insert(QStringLiteral("default"), parameter.defaultValue);
            map.insert(QStringLiteral("defaultText"), parameter.defaultText);
            map.insert(QStringLiteral("options"), parameter.options);
            parameters.append(map);
        }
        effect.insert(QStringLiteral("parameters"), parameters);
        result.append(effect);
    }
    return result;
}

EffectInstance EffectRegistry::create(const QString &effectId)
{
    EffectInstance instance;
    instance.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    instance.effectId = effectId;
    instance.enabled = true;
    const EffectDefinition *definition = find(effectId);
    if (!definition) {
        return instance;
    }
    for (const EffectParameterDef &parameter : definition->parameters) {
        if (parameter.type == QLatin1String("color")) {
            instance.parameters.insert(parameter.id, QColor(parameter.defaultText));
        } else if (parameter.type == QLatin1String("bool")) {
            instance.parameters.insert(parameter.id, parameter.defaultValue != 0.0);
        } else if (parameter.type == QLatin1String("text")
                   || parameter.type == QLatin1String("enum")) {
            instance.parameters.insert(parameter.id, parameter.defaultText);
        } else if (parameter.type == QLatin1String("point")) {
            instance.parameters.insert(
                parameter.id, QPointF(parameter.defaultValue, parameter.defaultText.toDouble()));
        } else if (parameter.type == QLatin1String("int")) {
            instance.parameters.insert(parameter.id, static_cast<int>(parameter.defaultValue));
        } else {
            instance.parameters.insert(parameter.id, parameter.defaultValue);
        }
    }
    return instance;
}

} // namespace Veyra
