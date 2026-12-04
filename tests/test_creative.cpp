#include "core/MediaAsset.h"
#include "core/Project.h"
#include "creative/BeatAnalyzer.h"
#include "creative/CreativePresets.h"
#include "creative/CreativeTypes.h"
#include "creative/EffectProcessor.h"
#include "creative/EffectRegistry.h"
#include "creative/TextRenderer.h"
#include "creative/TransitionProcessor.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"
#include "render/CreativeEvaluator.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>

#include <cmath>
#include <memory>
#include <QtTest>

using namespace Veyra;

namespace {

QImage solid(int width, int height, const QColor &color)
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(color);
    return image;
}

QImage checkerboard(int width, int height)
{
    QImage image(width, height, QImage::Format_ARGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.setPixelColor(x, y, ((x / 3 + y / 3) % 2) ? Qt::white : Qt::black);
        }
    }
    return image;
}

double meanLuma(const QImage &image)
{
    double sum = 0.0;
    qint64 count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            sum += 0.299 * color.red() + 0.587 * color.green() + 0.114 * color.blue();
            ++count;
        }
    }
    return count > 0 ? sum / count : 0.0;
}

double lumaVariance(const QImage &image)
{
    const double mean = meanLuma(image);
    double sum = 0.0;
    qint64 count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            const double luma = 0.299 * color.red() + 0.587 * color.green()
                                + 0.114 * color.blue();
            sum += (luma - mean) * (luma - mean);
            ++count;
        }
    }
    return count > 0 ? sum / count : 0.0;
}

int opaquePixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > 8) {
                ++count;
            }
        }
    }
    return count;
}

EffectInstance effect(const QString &id, const QVariantMap &parameters)
{
    EffectInstance instance = EffectRegistry::create(id);
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
        instance.parameters.insert(it.key(), it.value());
    }
    return instance;
}

MediaAsset makeAsset(const QString &id, MediaType type, qint64 durationMs)
{
    MediaAsset asset;
    asset.id = id;
    asset.name = QStringLiteral("fixture");
    asset.filePath = QStringLiteral("/tmp/fixture.mp4");
    asset.type = type;
    asset.durationMs = durationMs;
    asset.metadataReady = true;
    asset.fileSize = 1000;
    asset.frameRate = 30.0;
    return asset;
}

/// Writes a 22050 Hz mono 16-bit WAV with short clicks at a fixed BPM so the
/// analyser is exercised on real PCM rather than a mocked envelope.
QString writeClickTrack(const QTemporaryDir &dir, int bpm, double seconds)
{
    const int rate = 22050;
    const int samples = static_cast<int>(rate * seconds);
    QByteArray pcm(samples * 2, '\0');
    const double interval = 60.0 / bpm;
    for (int beat = 0; beat * interval < seconds; ++beat) {
        const int start = static_cast<int>(beat * interval * rate);
        for (int i = 0; i < rate / 40 && start + i < samples; ++i) {
            const double envelope = std::exp(-i / 80.0);
            const double value = std::sin(2.0 * M_PI * 880.0 * i / rate) * envelope;
            const auto sample = static_cast<qint16>(value * 18000.0);
            pcm[2 * (start + i)] = static_cast<char>(sample & 0xFF);
            pcm[2 * (start + i) + 1] = static_cast<char>((sample >> 8) & 0xFF);
        }
    }
    const QString path = dir.filePath(QStringLiteral("click-%1.wav").arg(bpm));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    const int dataSize = pcm.size();
    const int chunkSize = 36 + dataSize;
    stream.writeRawData("RIFF", 4);
    stream << chunkSize;
    stream.writeRawData("WAVE", 4);
    stream.writeRawData("fmt ", 4);
    stream << 16;
    stream << static_cast<qint16>(1);          // PCM
    stream << static_cast<qint16>(1);          // mono
    stream << rate;
    stream << rate * 2;                        // byte rate
    stream << static_cast<qint16>(2);          // block align
    stream << static_cast<qint16>(16);         // bits
    stream.writeRawData("data", 4);
    stream << dataSize;
    stream.writeRawData(pcm.constData(), dataSize);
    file.close();
    return path;
}

} // namespace

class CreativeTest : public QObject
{
    Q_OBJECT

private slots:
    void keyframeInterpolation();
    void animatedValueEditing();
    void speedCurveMapping();
    void effectRegistryIsComplete();
    void effectStackOrderAndDisable();
    void colorEffectsChangePixels();
    void blurEffectsReduceDetail();
    void pixelParametersFollowRenderScale();
    void distortionEffectsChangePixels();
    void cinematicEffectsChangePixels();
    void transformScalesAndFades();
    void maskRestrictsAlpha_data();
    void maskRestrictsAlpha();
    void textRendersUnicodeAndReveal();
    void textBlurSpreadsAlpha();
    void captionsRenderAtTheirCue();
    void transitionsComposite_data();
    void transitionsComposite();
    void creativeClipSerializationRoundTrip();
    void presetsApplyRealPayloads();
    void userPresetsRoundTrip();
    void beatAnalyzerDetectsTempo();
    void timelineStoresCreativeAndRetimes();
    void timelineUndoRestoresCreative();
};

void CreativeTest::keyframeInterpolation()
{
    AnimatedValue value;
    value.animated = true;
    value.setKey(0.0, 0.0, Interpolation::Linear);
    value.setKey(10.0, 10.0, Interpolation::Linear);
    QVERIFY(std::abs(value.evaluate(5.0) - 5.0) < 0.01);
    QVERIFY(std::abs(value.evaluate(-5.0) - 0.0) < 0.01);
    QVERIFY(std::abs(value.evaluate(20.0) - 10.0) < 0.01);

    AnimatedValue hold;
    hold.animated = true;
    hold.setKey(0.0, 2.0, Interpolation::Hold);
    hold.setKey(10.0, 8.0, Interpolation::Hold);
    QCOMPARE(hold.evaluate(9.9), 2.0);
    QCOMPARE(hold.evaluate(10.0), 8.0);

    AnimatedValue eased;
    eased.animated = true;
    eased.setKey(0.0, 0.0, Interpolation::EaseInOut);
    eased.setKey(10.0, 100.0, Interpolation::EaseInOut);
    QVERIFY(eased.evaluate(0.0) >= 0.0 && eased.evaluate(0.0) < 0.1);
    QVERIFY(eased.evaluate(10.0) > 99.9);
    QVERIFY(eased.evaluate(5.0) > 40.0 && eased.evaluate(5.0) < 60.0);

    QVERIFY(std::abs(cubicBezier(0.0, QPointF(0.42, 0.0), QPointF(0.58, 1.0))) < 0.001);
    QVERIFY(std::abs(cubicBezier(1.0, QPointF(0.42, 0.0), QPointF(0.58, 1.0)) - 1.0) < 0.001);
    bool ok = false;
    QCOMPARE(interpolationFromKey(QStringLiteral("easeInOut"), &ok), Interpolation::EaseInOut);
    QVERIFY(ok);
}

void CreativeTest::animatedValueEditing()
{
    AnimatedValue value;
    value.animated = true;
    value.setKey(4.0, 12.0);
    value.setKey(1.0, 3.0);
    QCOMPARE(value.keys.size(), 2);
    // Keys are sorted after insertion so evaluation stays deterministic.
    QCOMPARE(value.keys.first().frame, 1.0);
    QCOMPARE(value.indexAt(4.0), 1);
    QVERIFY(value.removeKey(4.0));
    QCOMPARE(value.keys.size(), 1);
    QVERIFY(!value.removeKey(99.0));
}

void CreativeTest::speedCurveMapping()
{
    const SpeedCurve slow = SpeedCurve::preset(QStringLiteral("slowMotion"));
    QVERIFY(std::abs(slow.averageSpeed() - 0.5) < 0.02);
    const qint64 mapped = slow.mapToSourceUs(0, 1'000'000, 0.5);
    QVERIFY(std::abs(mapped - 500'000) < 5'000);

    SpeedCurve reverse;
    reverse.enabled = true;
    reverse.reverse = true;
    reverse.points = {SpeedPoint{0.0, 1.0, Interpolation::Linear},
                      SpeedPoint{1.0, 1.0, Interpolation::Linear}};
    QVERIFY(reverse.sourceFractionAt(0.0) > 0.99);
    QVERIFY(reverse.sourceFractionAt(1.0) < 0.01);
    const double roundTrip = reverse.outputFractionForSourceFraction(reverse.sourceFractionAt(0.3));
    QVERIFY(std::abs(roundTrip - 0.3) < 0.01);

    SpeedCurve ramp = SpeedCurve::preset(QStringLiteral("speedRamp"));
    const qint64 first = ramp.mapToSourceUs(0, 1'000'000, 0.25);
    const qint64 middle = ramp.mapToSourceUs(0, 1'000'000, 0.5);
    QVERIFY(middle > first);
}

void CreativeTest::effectRegistryIsComplete()
{
    QVERIFY(EffectRegistry::effects().size() >= 48);
    const QVariantList catalog = EffectRegistry::catalog();
    QCOMPARE(catalog.size(), EffectRegistry::effects().size());
    for (const EffectDefinition &definition : EffectRegistry::effects()) {
        const EffectInstance instance = EffectRegistry::create(definition.id);
        QCOMPARE(instance.effectId, definition.id);
        QVERIFY(!instance.id.isEmpty());
        for (const EffectParameterDef &parameter : definition.parameters) {
            QVERIFY2(instance.parameters.contains(parameter.id), qPrintable(definition.id));
        }
    }
    QVERIFY(EffectRegistry::categories().size() >= 4);
}

void CreativeTest::effectStackOrderAndDisable()
{
    const QImage source = solid(8, 8, QColor(100, 100, 100));
    EffectInstance brighten = effect(QStringLiteral("brightness"),
                                     {{QStringLiteral("amount"), 0.3}});
    EffectInstance invert = effect(QStringLiteral("invert"),
                                   {{QStringLiteral("amount"), 1.0}});

    const QImage brightFirst =
        EffectProcessor::applyStack(source, {brighten, invert}, 0.0);
    const QImage invertFirst =
        EffectProcessor::applyStack(source, {invert, brighten}, 0.0);
    QVERIFY(brightFirst.pixel(0, 0) != invertFirst.pixel(0, 0));

    EffectInstance disabled = invert;
    disabled.enabled = false;
    const QImage skipped = EffectProcessor::applyStack(source, {disabled}, 0.0);
    QCOMPARE(skipped.pixel(0, 0), source.pixel(0, 0));

    // Animated parameters must be evaluated at the supplied clip-local frame.
    EffectInstance animated = effect(QStringLiteral("brightness"),
                                     {{QStringLiteral("amount"), 0.0}});
    animated.animations.insert(
        QStringLiteral("amount"),
        AnimatedValue{true, 0.0, {Keyframe{0.0, -0.4, Interpolation::Linear},
                                  Keyframe{10.0, 0.4, Interpolation::Linear}}});
    const QImage dark = EffectProcessor::applyEffect(source, animated, 0.0);
    const QImage bright = EffectProcessor::applyEffect(source, animated, 10.0);
    QVERIFY(meanLuma(bright) > meanLuma(dark));
}

void CreativeTest::colorEffectsChangePixels()
{
    const QImage gray = solid(16, 16, QColor(100, 100, 100));
    const QImage brighter = EffectProcessor::applyEffect(
        gray, effect(QStringLiteral("brightness"), {{QStringLiteral("amount"), 0.2}}), 0.0);
    QVERIFY(meanLuma(brighter) > meanLuma(gray));

    const QImage inverted = EffectProcessor::applyEffect(
        gray, effect(QStringLiteral("invert"), {{QStringLiteral("amount"), 1.0}}), 0.0);
    QVERIFY(qRed(inverted.pixel(0, 0)) > 140);

    const QImage reddish = EffectProcessor::applyEffect(
        gray, effect(QStringLiteral("temperature"), {{QStringLiteral("amount"), 0.5}}), 0.0);
    QVERIFY(qRed(reddish.pixel(0, 0)) > qBlue(reddish.pixel(0, 0)));

    const QImage desaturated = EffectProcessor::applyEffect(
        solid(8, 8, QColor(200, 20, 20)),
        effect(QStringLiteral("saturation"), {{QStringLiteral("amount"), 0.0}}), 0.0);
    const QColor pixel = desaturated.pixelColor(4, 4);
    QVERIFY(std::abs(pixel.red() - pixel.green()) < 4);
    QVERIFY(std::abs(pixel.green() - pixel.blue()) < 4);
}

void CreativeTest::blurEffectsReduceDetail()
{
    const QImage detail = checkerboard(32, 32);
    const double before = lumaVariance(detail);
    const QImage blurred = EffectProcessor::applyEffect(
        detail, effect(QStringLiteral("gaussianBlur"), {{QStringLiteral("radius"), 3.0}}), 0.0);
    QVERIFY(lumaVariance(blurred) < before * 0.6);

    const QImage sharpened = EffectProcessor::applyEffect(
        detail, effect(QStringLiteral("sharpen"), {{QStringLiteral("amount"), 0.8}}), 0.0);
    QVERIFY(lumaVariance(sharpened) >= before * 0.9);
}

void CreativeTest::pixelParametersFollowRenderScale()
{
    const QImage source = checkerboard(48, 48);
    const EffectInstance blur =
        effect(QStringLiteral("gaussianBlur"), {{QStringLiteral("radius"), 8.0}});
    const QImage full = EffectProcessor::applyEffect(source, blur, 0.0, 1.0);
    const QImage half =
        EffectProcessor::applyEffect(source, blur, 0.0, 0.5);
    const EffectInstance halfRadius =
        effect(QStringLiteral("gaussianBlur"), {{QStringLiteral("radius"), 4.0}});
    const QImage reference = EffectProcessor::applyEffect(source, halfRadius, 0.0, 1.0);
    QCOMPARE(half, reference);
    QVERIFY(full != half);
}

void CreativeTest::distortionEffectsChangePixels()
{
    QImage gradient(32, 32, QImage::Format_ARGB32);
    for (int y = 0; y < gradient.height(); ++y) {
        for (int x = 0; x < gradient.width(); ++x) {
            gradient.setPixelColor(x, y, QColor(x * 8, y * 8, 128));
        }
    }
    const QImage pixelated = EffectProcessor::applyEffect(
        gradient, effect(QStringLiteral("pixelate"), {{QStringLiteral("size"), 8}}), 0.0);
    QCOMPARE(pixelated.pixelColor(1, 1), pixelated.pixelColor(6, 6));
    QVERIFY(pixelated.pixelColor(0, 0) != gradient.pixelColor(0, 0)
            || pixelated.pixelColor(8, 8) != gradient.pixelColor(8, 8));

    const QImage glitched = EffectProcessor::applyEffect(
        gradient, effect(QStringLiteral("digitalGlitch"), {{QStringLiteral("amount"), 1.0}}), 7.0);
    int differences = 0;
    for (int y = 0; y < gradient.height(); ++y) {
        for (int x = 0; x < gradient.width(); ++x) {
            if (glitched.pixel(x, y) != gradient.pixel(x, y)) {
                ++differences;
            }
        }
    }
    QVERIFY(differences > 0);

    const QImage wave = EffectProcessor::applyEffect(
        gradient, effect(QStringLiteral("wave"), {{QStringLiteral("amplitude"), 6.0}}), 0.0);
    QVERIFY(wave.pixel(16, 16) != gradient.pixel(16, 16));
}

void CreativeTest::cinematicEffectsChangePixels()
{
    const QImage white = solid(32, 32, QColor(220, 220, 220));
    const QImage vignette = EffectProcessor::applyEffect(
        white, effect(QStringLiteral("vignette"), {{QStringLiteral("amount"), 0.8}}), 0.0);
    QVERIFY(qRed(vignette.pixel(0, 0)) < qRed(vignette.pixel(16, 16)));

    const QImage grain = EffectProcessor::applyEffect(
        white, effect(QStringLiteral("filmGrain"), {{QStringLiteral("amount"), 0.5}}), 3.0);
    QVERIFY(lumaVariance(grain) > lumaVariance(white));

    const QImage posterized = EffectProcessor::applyEffect(
        QImage(1, 1, QImage::Format_ARGB32), effect(QStringLiteral("posterize"),
                                                    {{QStringLiteral("levels"), 2}}), 0.0);
    QVERIFY(!posterized.isNull());
}

void CreativeTest::transformScalesAndFades()
{
    const QImage source = solid(40, 40, QColor(200, 60, 60));

    TransformState faded;
    faded.enabled = true;
    faded.opacity = 0.5;
    const QImage half = EffectProcessor::applyTransform(source, faded, 1.0);
    QCOMPARE(half.size(), source.size());
    const int alpha = qAlpha(half.pixel(20, 20));
    QVERIFY(alpha > 110 && alpha < 145);

    TransformState scaled;
    scaled.enabled = true;
    scaled.scaleX = 0.5;
    scaled.scaleY = 0.5;
    const QImage small = EffectProcessor::applyTransform(source, scaled, 1.0);
    QVERIFY(qAlpha(small.pixel(1, 1)) < 10);
    QVERIFY(qAlpha(small.pixel(20, 20)) > 200);

    TransformState moved;
    moved.enabled = true;
    moved.positionX = 0.25;
    const QImage offset = EffectProcessor::applyTransform(source, moved, 1.0);
    QVERIFY(qAlpha(offset.pixel(2, 20)) < qAlpha(offset.pixel(30, 20)));
}

void CreativeTest::maskRestrictsAlpha_data()
{
    QTest::addColumn<QString>("shape");
    QTest::newRow("rectangle") << QStringLiteral("rectangle");
    QTest::newRow("ellipse") << QStringLiteral("ellipse");
}

void CreativeTest::maskRestrictsAlpha()
{
    QFETCH(QString, shape);
    QImage image = solid(40, 40, QColor(255, 255, 255));
    MaskDef mask;
    mask.enabled = true;
    mask.shape = shape;
    mask.x = 0.0;
    mask.y = 0.0;
    mask.width = 0.5;
    mask.height = 1.0;
    mask.opacity = 1.0;
    EffectProcessor::applyMask(image, mask);
    QVERIFY(qAlpha(image.pixel(2, 20)) > 200);
    QVERIFY(qAlpha(image.pixel(38, 20)) < 10);

    QImage inverted = solid(40, 40, QColor(255, 255, 255));
    mask.invert = true;
    EffectProcessor::applyMask(inverted, mask);
    QVERIFY(qAlpha(inverted.pixel(2, 20)) < 10);
    QVERIFY(qAlpha(inverted.pixel(38, 20)) > 200);

    QImage feathered = solid(40, 40, QColor(255, 255, 255));
    mask.invert = false;
    mask.feather = 0.3;
    EffectProcessor::applyMask(feathered, mask);
    QVERIFY(qAlpha(feathered.pixel(19, 20)) > 0);
    QVERIFY(qAlpha(feathered.pixel(12, 20)) > qAlpha(feathered.pixel(19, 20)));
}

void CreativeTest::textRendersUnicodeAndReveal()
{
    TextLayer layer;
    layer.enabled = true;
    layer.text = QStringLiteral("Veyra ✓ título");
    layer.fontSize = 28;
    layer.color = Qt::white;
    layer.positionX = 0.5;
    layer.positionY = 0.5;
    const QImage full = TextRenderer::render(layer, QSize(320, 120));
    QVERIFY(opaquePixels(full) > 100);

    const QImage empty = TextRenderer::render(layer, QSize(320, 120), 0.0);
    QCOMPARE(opaquePixels(empty), 0);
    const QImage partial = TextRenderer::render(layer, QSize(320, 120), 0.5);
    QVERIFY(opaquePixels(partial) > 0);
    QVERIFY(opaquePixels(partial) < opaquePixels(full));

    const QImage unicode = TextRenderer::render(
        [] {
            TextLayer l;
            l.enabled = true;
            l.text = QStringLiteral("日本語 тест αβγ");
            l.fontSize = 24;
            l.color = Qt::white;
            return l;
        }(),
        QSize(360, 120));
    QVERIFY(opaquePixels(unicode) > 50);
}

void CreativeTest::textBlurSpreadsAlpha()
{
    TextLayer layer;
    layer.enabled = true;
    layer.text = QStringLiteral("Blur me");
    layer.fontSize = 36;
    layer.color = Qt::white;
    layer.positionX = 0.5;
    layer.positionY = 0.5;
    const QImage sharp = TextRenderer::render(layer, QSize(280, 100));
    layer.blur = 8.0;
    const QImage blurred = TextRenderer::render(layer, QSize(280, 100));
    int changed = 0;
    for (int y = 0; y < blurred.height(); ++y) {
        for (int x = 0; x < blurred.width(); ++x) {
            if (std::abs(qAlpha(blurred.pixel(x, y)) - qAlpha(sharp.pixel(x, y))) > 5) {
                ++changed;
            }
        }
    }
    QVERIFY(changed > 100);
    int softEdge = 0;
    for (int y = 0; y < blurred.height(); ++y) {
        for (int x = 0; x < blurred.width(); ++x) {
            const int alpha = qAlpha(blurred.pixel(x, y));
            if (alpha > 0 && alpha < 250) {
                ++softEdge;
            }
        }
    }
    QVERIFY(softEdge > 0);
}

void CreativeTest::captionsRenderAtTheirCue()
{
    CreativeClip clip;
    clip.captionStyle.enabled = true;
    clip.captionStyle.fontSize = 24;
    clip.captionStyle.color = Qt::white;
    clip.captions.append(CaptionCue{10, 20, QStringLiteral("Legenda teste")});

    const QImage base = solid(320, 180, QColor("#101010"));
    const QImage before = CreativeEvaluator::apply(clip, base, 5.0, QSize(320, 180));
    QCOMPARE(before, base);

    const QImage during = CreativeEvaluator::apply(clip, base, 15.0, QSize(320, 180));
    int changed = 0;
    for (int y = 0; y < during.height(); ++y) {
        for (int x = 0; x < during.width(); ++x) {
            if (during.pixel(x, y) != base.pixel(x, y)) {
                ++changed;
            }
        }
    }
    QVERIFY2(changed > 100, "The active caption must be composited on the frame.");

    const QImage after = CreativeEvaluator::apply(clip, base, 25.0, QSize(320, 180));
    QCOMPARE(after, base);

    clip.captionStyle.enabled = false;
    QCOMPARE(CreativeEvaluator::apply(clip, base, 15.0, QSize(320, 180)), base);
}

void CreativeTest::transitionsComposite_data()
{
    QTest::addColumn<QString>("type");
    QTest::newRow("crossDissolve") << QStringLiteral("crossDissolve");
    QTest::newRow("dipToBlack") << QStringLiteral("dipToBlack");
    QTest::newRow("dipToWhite") << QStringLiteral("dipToWhite");
    QTest::newRow("wipeLeft") << QStringLiteral("wipeLeft");
    QTest::newRow("wipeRight") << QStringLiteral("wipeRight");
    QTest::newRow("slideLeft") << QStringLiteral("slideLeft");
    QTest::newRow("zoomIn") << QStringLiteral("zoomIn");
    QTest::newRow("blurTransition") << QStringLiteral("blurTransition");
    QTest::newRow("flashTransition") << QStringLiteral("flashTransition");
}

void CreativeTest::transitionsComposite()
{
    QFETCH(QString, type);
    const QSize canvas(64, 64);
    const QImage previous = solid(64, 64, QColor(200, 0, 0));
    const QImage current = solid(64, 64, QColor(0, 0, 200));
    TransitionDef transition;
    transition.type = type;
    transition.durationFrames = 10;

    const QImage start = TransitionProcessor::composite(current, previous, transition, 0.0, canvas);
    const QImage end = TransitionProcessor::composite(current, previous, transition, 1.0, canvas);
    QCOMPARE(start.size(), canvas);
    QCOMPARE(end.size(), canvas);

    if (type == QLatin1String("crossDissolve")) {
        QVERIFY(meanLuma(start) > 0.0);
        QVERIFY(qBlue(end.pixel(32, 32)) > qRed(end.pixel(32, 32)));
    } else if (type == QLatin1String("dipToBlack")) {
        const QImage middle =
            TransitionProcessor::composite(current, previous, transition, 0.5, canvas);
        QVERIFY(meanLuma(middle) < 10.0);
    } else if (type == QLatin1String("dipToWhite")) {
        const QImage middle =
            TransitionProcessor::composite(current, previous, transition, 0.5, canvas);
        QVERIFY(meanLuma(middle) > 245.0);
    } else if (type == QLatin1String("wipeRight")) {
        QVERIFY(qBlue(end.pixel(60, 32)) > 190);
    } else if (type == QLatin1String("flashTransition")) {
        const QImage middle =
            TransitionProcessor::composite(current, previous, transition, 0.5, canvas);
        QVERIFY(meanLuma(middle) > meanLuma(start));
    }
    QVERIFY(!TransitionProcessor::types().isEmpty());
    QVERIFY(!TransitionProcessor::label(type).isEmpty());
}

void CreativeTest::creativeClipSerializationRoundTrip()
{
    CreativeClip clip;
    clip.effects.append(effect(QStringLiteral("brightness"),
                              {{QStringLiteral("amount"), 0.15}}));
    clip.effects.first().animations.insert(
        QStringLiteral("amount"),
        AnimatedValue{true, 0.15, {Keyframe{0.0, 0.0, Interpolation::EaseIn},
                                   Keyframe{20.0, 0.4, Interpolation::EaseOut}}});
    clip.transform.enabled = true;
    clip.transform.scaleX = 1.2;
    clip.transform.rotation = 15.0;
    clip.speed = SpeedCurve::preset(QStringLiteral("speedRamp"));
    clip.speed.reverse = true;
    clip.text.enabled = true;
    clip.text.text = QStringLiteral("Round trip ✓");
    clip.text.fontSize = 44;
    clip.mask.enabled = true;
    clip.mask.shape = QStringLiteral("ellipse");
    clip.mask.feather = 0.12;
    clip.transitionIn.type = QStringLiteral("crossDissolve");
    clip.transitionIn.durationFrames = 9;
    clip.transitionOut.type = QStringLiteral("fadeOut");
    clip.transitionOut.durationFrames = 6;
    clip.animations.insert(QStringLiteral("transform.opacity"),
                           AnimatedValue{true, 1.0, {Keyframe{0.0, 0.0},
                                                    Keyframe{12.0, 1.0}}});

    const QJsonObject json = clip.toJson();
    const CreativeClip restored = CreativeClip::fromJson(json);
    QCOMPARE(restored.toJson(), json);
    QCOMPARE(restored.effects.size(), 1);
    QCOMPARE(restored.text.text, clip.text.text);
    QCOMPARE(restored.mask.shape, QStringLiteral("ellipse"));
    QVERIFY(restored.speed.enabled);
    QVERIFY(restored.speed.reverse);
    QCOMPARE(restored.transitionIn.durationFrames, 9.0);
    QVERIFY(restored.animations.contains(QStringLiteral("transform.opacity")));
    QCOMPARE(restored.effectiveSpeed(1.0), clip.effectiveSpeed(1.0));
}

void CreativeTest::presetsApplyRealPayloads()
{
    QVERIFY(CreativePresets::builtIn().size() >= 15);
    const CreativePreset *cinematic = CreativePresets::find(QStringLiteral("look.cinematic"));
    QVERIFY(cinematic);
    CreativeClip clip;
    CreativePresets::apply(clip, *cinematic);
    QVERIFY(clip.effects.size() >= 4);

    const CreativePreset *title = CreativePresets::find(QStringLiteral("text.titlePop"));
    QVERIFY(title);
    CreativePresets::apply(clip, *title);
    QVERIFY(clip.text.enabled);
    QVERIFY(clip.animations.contains(QStringLiteral("text.scaleX")));

    const CreativePreset *speed = CreativePresets::find(QStringLiteral("speed.ramp"));
    QVERIFY(speed);
    CreativePresets::apply(clip, *speed);
    QVERIFY(clip.speed.enabled);
    QVERIFY(!clip.speed.points.isEmpty());
}

void CreativeTest::userPresetsRoundTrip()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString directory = CreativePresets::userPresetDirectory();
    QVERIFY(!directory.isEmpty());

    CreativeClip clip;
    clip.effects.append(effect(QStringLiteral("contrast"),
                              {{QStringLiteral("amount"), 0.25}}));
    clip.text.enabled = true;
    clip.text.text = QStringLiteral("User preset ✓");

    QString error;
    QString createdId;
    const QString name = QStringLiteral("Test preset %1").arg(
        QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    QVERIFY2(CreativePresets::saveUserPreset(name, QStringLiteral("user"), clip.toJson(),
                                             &error, &createdId),
             qPrintable(error));
    QVERIFY(createdId.startsWith(QLatin1String("user.")));

    bool found = false;
    for (const CreativePreset &preset : CreativePresets::all()) {
        if (preset.id == createdId) {
            found = true;
            QCOMPARE(preset.name, name);
            QVERIFY(!preset.builtIn);
        }
    }
    QVERIFY(found);

    const CreativePreset *preset = CreativePresets::find(createdId);
    QVERIFY(preset);
    CreativeClip applied;
    CreativePresets::apply(applied, *preset);
    QCOMPARE(applied.effects.size(), 1);
    QCOMPARE(applied.text.text, QStringLiteral("User preset ✓"));

    QTemporaryDir exportDir;
    QVERIFY(exportDir.isValid());
    const QString exportPath = exportDir.filePath(QStringLiteral("export-test.json"));
    QVERIFY2(CreativePresets::exportPreset(createdId, exportPath, &error), qPrintable(error));
    QVERIFY(QFile::exists(exportPath));

    QVERIFY2(CreativePresets::deleteUserPreset(createdId, &error), qPrintable(error));
    QVERIFY(CreativePresets::find(createdId) == nullptr);
}

void CreativeTest::beatAnalyzerDetectsTempo()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeClickTrack(dir, 120, 4.0);
    QVERIFY(!path.isEmpty());
    QString error;
    const BeatAnalysis analysis = BeatAnalyzer::analyze(path, 0.6, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(analysis.markers.size() >= 4);
    QVERIFY2(analysis.bpm > 105.0 && analysis.bpm < 135.0,
             qPrintable(QStringLiteral("bpm=%1").arg(analysis.bpm)));
    for (const BeatMarker &marker : analysis.markers) {
        QVERIFY(marker.timeUs >= 0);
    }
}

void CreativeTest::timelineStoresCreativeAndRetimes()
{
    MediaBinModel bin;
    const QString assetId = QStringLiteral("33333333-3333-3333-3333-333333333333");
    QVERIFY(bin.addAsset(makeAsset(assetId, MediaType::Video, 10'000)));
    Timeline timeline(&bin, 30.0);
    const QString clipId = timeline.addClip(assetId, timeline.trackIdAt(1), 0);
    QVERIFY(!clipId.isEmpty());
    const qint64 normalDuration = timeline.clipInfo(clipId).value(QStringLiteral("durationFrames")).toLongLong();

    CreativeClip creative;
    creative.speed.enabled = true;
    creative.speed.points = {SpeedPoint{0.0, 0.5, Interpolation::Linear},
                             SpeedPoint{1.0, 0.5, Interpolation::Linear}};
    QVERIFY(timeline.setClipCreative(clipId, creative, QStringLiteral("Slow down")));
    const QVariantMap info = timeline.clipInfo(clipId);
    QVERIFY(info.value(QStringLiteral("creative")).toMap().contains(QStringLiteral("speed")));
    QVERIFY(info.value(QStringLiteral("durationFrames")).toLongLong() > normalDuration);

    const QJsonObject document = timeline.toJson();
    Timeline restored(&bin, 30.0);
    QString error;
    QVERIFY2(restored.fromJson(document, &error), qPrintable(error));
    const auto restoredClip = restored.clipById(clipId);
    QVERIFY(restoredClip.has_value());
    QVERIFY(restoredClip->creative.speed.enabled);
    QCOMPARE(restoredClip->creative.speed.points.size(), 2);
}

void CreativeTest::timelineUndoRestoresCreative()
{
    MediaBinModel bin;
    const QString assetId = QStringLiteral("44444444-4444-4444-4444-444444444444");
    QVERIFY(bin.addAsset(makeAsset(assetId, MediaType::Video, 10'000)));
    Timeline timeline(&bin, 30.0);
    const QString clipId = timeline.addClip(assetId, timeline.trackIdAt(1), 0);
    QVERIFY(!clipId.isEmpty());

    CreativeClip creative;
    creative.text.enabled = true;
    creative.text.text = QStringLiteral("Undo me");
    QVERIFY(timeline.setClipCreative(clipId, creative, QStringLiteral("Add text")));
    auto after = timeline.clipById(clipId);
    QVERIFY(after.has_value() && after->creative.text.enabled);

    timeline.undo();
    auto undone = timeline.clipById(clipId);
    QVERIFY(undone.has_value());
    QVERIFY(!undone->creative.text.enabled);

    timeline.redo();
    auto redone = timeline.clipById(clipId);
    QVERIFY(redone.has_value());
    QVERIFY(redone->creative.text.enabled);
    QCOMPARE(redone->creative.text.text, QStringLiteral("Undo me"));
}

QTEST_MAIN(CreativeTest)
#include "test_creative.moc"
