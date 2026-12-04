#include "core/MediaAsset.h"
#include "creative/CreativeTypes.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"
#include "render/RenderPlan.h"
#include "render/TimelineRenderer.h"

#include <QColor>

#include <algorithm>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

class RenderTest : public QObject
{
    Q_OBJECT

private slots:
    void planOrdersTracksBottomFirst();
    void compositesOverlayWithTransform();
    void crossDissolveMixesAtMidpoint();
    void firstClipTransitionFadesFromBlack();
    void frameCacheStaysInsideBudget();
    void decoderPoolStaysBounded();
    void rippleDeleteClosesTheGap();
};

namespace {

QString makeStill(const QTemporaryDir &dir, const QString &name, const QColor &color)
{
    const QString path = dir.filePath(name);
    QImage image(320, 180, QImage::Format_ARGB32);
    image.fill(color);
    return image.save(path) ? path : QString();
}

MediaAsset addStill(MediaBinModel &bin, const QString &path, const QString &name)
{
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = name;
    asset.filePath = path;
    asset.type = MediaType::Image;
    asset.durationMs = 1000;
    asset.width = 320;
    asset.height = 180;
    asset.metadataReady = true;
    bin.addAsset(asset);
    return asset;
}

QString videoTrackId(const Timeline &timeline)
{
    for (const TimelineTrack &track : timeline.tracks()) {
        if (track.kind == TrackKind::Video && track.name == QStringLiteral("Video 1")) {
            return track.id;
        }
    }
    return timeline.tracks().isEmpty() ? QString() : timeline.tracks().constLast().id;
}

QColor pixelAt(const QImage &image, double x, double y)
{
    return image.pixelColor(std::clamp(static_cast<int>(x * image.width()), 0,
                                       image.width() - 1),
                            std::clamp(static_cast<int>(y * image.height()), 0,
                                       image.height() - 1));
}

} // namespace

void RenderTest::planOrdersTracksBottomFirst()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    const QString bluePath = makeStill(dir, QStringLiteral("blue.png"), Qt::blue);
    QVERIFY(!redPath.isEmpty() && !bluePath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    const MediaAsset blue = addStill(bin, bluePath, QStringLiteral("blue.png"));

    Timeline timeline(&bin, 30.0);
    const QString videoTrack = videoTrackId(timeline);
    QVERIFY(!videoTrack.isEmpty());
    const QString overlayTrack = timeline.tracks().constFirst().id;

    const QString baseClip = timeline.addClip(red.id, videoTrack, 0);
    const QString overlayClip = timeline.addClip(blue.id, overlayTrack, 0);
    QVERIFY(!baseClip.isEmpty() && !overlayClip.isEmpty());

    const RenderPlan plan = RenderPlanner::build(timeline, bin, QSize(320, 180));
    QCOMPARE(plan.layers.size(), 2);
    // Bottom-most first: the base video track paints before the overlay.
    QCOMPARE(plan.layers.constFirst().clipId, baseClip);
    QCOMPARE(plan.layers.constLast().clipId, overlayClip);
    QCOMPARE(plan.layersAt(0).size(), 2);
    QVERIFY(plan.layersAt(100).isEmpty());
}

void RenderTest::compositesOverlayWithTransform()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    const QString bluePath = makeStill(dir, QStringLiteral("blue.png"), Qt::blue);
    QVERIFY(!redPath.isEmpty() && !bluePath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    const MediaAsset blue = addStill(bin, bluePath, QStringLiteral("blue.png"));

    Timeline timeline(&bin, 30.0);
    const QString videoTrack = videoTrackId(timeline);
    const QString overlayTrack = timeline.tracks().constFirst().id;
    QVERIFY(!timeline.addClip(red.id, videoTrack, 0).isEmpty());
    const QString overlayClip = timeline.addClip(blue.id, overlayTrack, 0);
    QVERIFY(!overlayClip.isEmpty());

    CreativeClip creative;
    creative.transform.enabled = true;
    creative.transform.scaleX = 0.5;
    creative.transform.scaleY = 0.5;
    QVERIFY(timeline.setClipCreative(overlayClip, creative, QStringLiteral("Transform")));

    const RenderPlan plan = RenderPlanner::build(timeline, bin, QSize(320, 180));
    RenderSession session;
    const QImage frame = session.render(plan, 0, QSize(320, 180));
    QVERIFY(!frame.isNull());
    QCOMPARE(pixelAt(frame, 0.5, 0.5), QColor(Qt::blue));
    QCOMPARE(pixelAt(frame, 0.04, 0.08), QColor(Qt::red));
}

void RenderTest::crossDissolveMixesAtMidpoint()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    const QString bluePath = makeStill(dir, QStringLiteral("blue.png"), Qt::blue);
    QVERIFY(!redPath.isEmpty() && !bluePath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    const MediaAsset blue = addStill(bin, bluePath, QStringLiteral("blue.png"));

    Timeline timeline(&bin, 30.0);
    const QString videoTrack = videoTrackId(timeline);
    QVERIFY(!timeline.addClip(red.id, videoTrack, 0).isEmpty());
    const QString second = timeline.addClip(blue.id, videoTrack, 30);
    QVERIFY(!second.isEmpty());

    CreativeClip creative;
    creative.transitionIn.type = QStringLiteral("crossDissolve");
    creative.transitionIn.durationFrames = 10.0;
    QVERIFY(timeline.setClipCreative(second, creative, QStringLiteral("Transition")));

    const RenderPlan plan = RenderPlanner::build(timeline, bin, QSize(320, 180));
    const RenderLayer *layer = plan.layerById(second);
    QVERIFY(layer != nullptr);
    QVERIFY(layer->transitionIn.has_value());
    QCOMPARE(layer->transitionIn->startFrame, 30);
    QCOMPARE(layer->transitionIn->endFrame, 40);
    QVERIFY(layer->transitionIn->animatePartner);
    // The outgoing side replays the previous clip's last ten frames instead
    // of freezing on one still.
    QCOMPARE(layer->transitionIn->partnerFrameAt(30), 20);
    QCOMPARE(layer->transitionIn->partnerFrameAt(34), 24);
    QCOMPARE(layer->transitionIn->partnerFrameAt(39), 29);

    RenderSession session;
    const QImage frame = session.render(plan, 34, QSize(320, 180));
    const QColor mixed = pixelAt(frame, 0.5, 0.5);
    QVERIFY2(mixed.red() > 40 && mixed.blue() > 40,
             qPrintable(QStringLiteral("Expected a red/blue mix, got %1,%2,%3")
                            .arg(mixed.red())
                            .arg(mixed.green())
                            .arg(mixed.blue())));
}

void RenderTest::firstClipTransitionFadesFromBlack()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    QVERIFY(!redPath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    Timeline timeline(&bin, 30.0);
    const QString first = timeline.addClip(red.id, videoTrackId(timeline), 0);
    QVERIFY(!first.isEmpty());

    CreativeClip creative;
    creative.transitionIn.type = QStringLiteral("fadeIn");
    creative.transitionIn.durationFrames = 10.0;
    QVERIFY(timeline.setClipCreative(first, creative, QStringLiteral("Fade in")));

    const RenderPlan plan = RenderPlanner::build(timeline, bin, QSize(320, 180));
    const RenderLayer *layer = plan.layerById(first);
    QVERIFY(layer != nullptr);
    QVERIFY(layer->transitionIn.has_value());
    QVERIFY(!layer->transitionIn->hasPartner);

    RenderSession session;
    const QColor start = pixelAt(session.render(plan, 0, QSize(320, 180)), 0.5, 0.5);
    const QColor end = pixelAt(session.render(plan, 9, QSize(320, 180)), 0.5, 0.5);
    QVERIFY2(start.red() < 80, "The first frame should start near black.");
    QCOMPARE(end, QColor(Qt::red));
}

void RenderTest::frameCacheStaysInsideBudget()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    QVERIFY(!redPath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    Timeline timeline(&bin, 30.0);
    QVERIFY(!timeline.addClip(red.id, videoTrackId(timeline), 0).isEmpty());
    const RenderPlan plan = RenderPlanner::build(timeline, bin, QSize(320, 180));

    RenderSession session(1); // 1 MB
    for (int i = 0; i < 12; ++i) {
        QVERIFY(!session.render(plan, i, QSize(320, 180)).isNull());
    }
    const RenderSessionStats stats = session.stats();
    QVERIFY(stats.cacheBytes <= 1024 * 1024);
    QVERIFY(stats.decodedFrames > 0);
}

void RenderTest::decoderPoolStaysBounded()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    QVERIFY(!redPath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    Timeline timeline(&bin, 30.0);
    const QString track = videoTrackId(timeline);
    for (int i = 0; i < 15; ++i) {
        QVERIFY(!timeline.addClip(red.id, track, i * 150).isEmpty());
    }

    const RenderPlan plan = RenderPlanner::build(timeline, bin, QSize(320, 180));
    RenderSession session;
    for (int i = 0; i < 15; ++i) {
        QVERIFY(!session.render(plan, i * 150, QSize(320, 180)).isNull());
    }
    QVERIFY(session.stats().openDecoders <= 12);
}

void RenderTest::rippleDeleteClosesTheGap()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString redPath = makeStill(dir, QStringLiteral("red.png"), Qt::red);
    QVERIFY(!redPath.isEmpty());

    MediaBinModel bin;
    const MediaAsset red = addStill(bin, redPath, QStringLiteral("red.png"));
    Timeline timeline(&bin, 30.0);
    const QString track = videoTrackId(timeline);
    const QString first = timeline.addClip(red.id, track, 0);
    const QString second = timeline.addClip(red.id, track, 30);
    QVERIFY(!first.isEmpty() && !second.isEmpty());
    QCOMPARE(timeline.clipById(second)->startFrame, 30);
    QVERIFY(timeline.removeClipsRipple({first}));
    const auto moved = timeline.clipById(second);
    QVERIFY(moved.has_value());
    QCOMPARE(moved->startFrame, 0);

    timeline.undo();
    QVERIFY(timeline.clipById(first).has_value());
    QCOMPARE(timeline.clipById(second)->startFrame, 30);
}

QTEST_MAIN(RenderTest)
#include "test_render.moc"
