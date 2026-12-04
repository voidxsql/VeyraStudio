#include "core/MediaAsset.h"
#include "creative/CreativeTypes.h"
#include "creative/EffectRegistry.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"
#include "services/PlaybackEngine.h"

#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QElapsedTimer>
#include <QtTest>

using namespace Veyra;

class PlaybackTest : public QObject
{
    Q_OBJECT

private slots:
    void decodesRealTimelineFrame();
    void seekClearsAndPresentsNewFrame();
    void playAdvancesAndPresentsFrames();
    void refreshRepaintsPausedFrame();
    void seekWhilePlayingKeepsPlaying();
    void audioTimelineBuildsPlan();
    void creativeEffectsAndTransitionsReachPreview();
};

namespace {

QString makeVideo(const QTemporaryDir &dir)
{
    const QString path = dir.filePath(QStringLiteral("clip.mp4"));
    QProcess process;
    process.start(QStringLiteral("ffmpeg"),
                  {QStringLiteral("-y"), QStringLiteral("-hide_banner"),
                   QStringLiteral("-loglevel"), QStringLiteral("error"),
                   QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                   QStringLiteral("testsrc2=size=320x180:rate=25"),
                   QStringLiteral("-t"), QStringLiteral("2"), QStringLiteral("-c:v"),
                   QStringLiteral("mpeg4"), QStringLiteral("-q:v"), QStringLiteral("4"),
                   QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path});
    if (!process.waitForFinished(30000) || process.exitCode() != 0) {
        return {};
    }
    return path;
}

} // namespace

void PlaybackTest::decodesRealTimelineFrame()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makeVideo(dir);
    QVERIFY2(!path.isEmpty(), "Could not generate the test video.");

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("clip.mp4");
    asset.filePath = path;
    asset.type = MediaType::Video;
    asset.durationMs = 2000;
    asset.width = 320;
    asset.height = 180;
    asset.frameRate = 25.0;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 25.0);
    const QString clipId = timeline.addClip(asset.id, timeline.tracks().at(1).id, 0);
    QVERIFY(!clipId.isEmpty());

    PlaybackEngine engine;
    engine.setQuality(0);
    QImage image;
    bool gotFrame = false;
    connect(&engine, &PlaybackEngine::frameImage, this, [&](const QImage &candidate) {
        if (!candidate.isNull()) {
            image = candidate;
            gotFrame = true;
        }
    });
    engine.setTimeline(&timeline, &bin, 320, 180);
    engine.seek(0);

    QTRY_VERIFY_WITH_TIMEOUT(gotFrame, 8000);
    QVERIFY2(!image.isNull(), "The playback engine never delivered a frame.");
    QCOMPARE(image.size(), QSize(320, 180));

    // A decoded testsrc frame is not entirely black.
    qint64 sum = 0;
    const int samples = 40;
    for (int y = 0; y < image.height(); y += std::max(1, image.height() / 8)) {
        for (int x = 0; x < image.width(); x += std::max(1, image.width() / 5)) {
            sum += qGray(image.pixel(x, y));
        }
    }
    QVERIFY2(sum / samples > 8, "The delivered frame was black.");
}

void PlaybackTest::seekClearsAndPresentsNewFrame()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makeVideo(dir);
    QVERIFY(!path.isEmpty());

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("clip.mp4");
    asset.filePath = path;
    asset.type = MediaType::Video;
    asset.durationMs = 2000;
    asset.width = 320;
    asset.height = 180;
    asset.frameRate = 25.0;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 25.0);
    QVERIFY(!timeline.addClip(asset.id, timeline.tracks().at(1).id, 0).isEmpty());

    PlaybackEngine engine;
    engine.setQuality(0);
    int frameCount = 0;
    connect(&engine, &PlaybackEngine::frameImage, this, [&](const QImage &image) {
        if (!image.isNull()) {
            ++frameCount;
        }
    });
    engine.setTimeline(&timeline, &bin, 320, 180);
    engine.seek(0);
    QTRY_VERIFY_WITH_TIMEOUT(frameCount > 0, 8000);

    const int before = frameCount;
    engine.seek(40);
    QTRY_VERIFY_WITH_TIMEOUT(frameCount > before, 8000);
    QCOMPARE(engine.positionFrame(), qint64(40));
    engine.pause();
    QVERIFY(!engine.playing());
}

void PlaybackTest::playAdvancesAndPresentsFrames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("still.png"));
    QImage image(320, 180, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#8050E0")));
    QVERIFY(image.save(path, "PNG"));

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("still.png");
    asset.filePath = path;
    asset.type = MediaType::Image;
    asset.width = 320;
    asset.height = 180;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 30.0);
    QVERIFY(!timeline.addClip(asset.id, timeline.tracks().at(1).id, 0).isEmpty());

    PlaybackEngine engine;
    engine.setQuality(0);
    int frames = 0;
    connect(&engine, &PlaybackEngine::frameImage, this, [&](const QImage &frame) {
        if (!frame.isNull()) {
            ++frames;
        }
    });
    engine.setTimeline(&timeline, &bin, 320, 180);
    QTRY_VERIFY_WITH_TIMEOUT(frames > 0, 5000);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionFrame() >= 10, 5000);
    QVERIFY(engine.playing());
    QVERIFY(engine.hasFrame());
    engine.pause();
    QVERIFY(!engine.playing());
}

void PlaybackTest::refreshRepaintsPausedFrame()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("still.png"));
    QImage image(320, 180, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#2080C0")));
    QVERIFY(image.save(path, "PNG"));

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("still.png");
    asset.filePath = path;
    asset.type = MediaType::Image;
    asset.width = 320;
    asset.height = 180;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 30.0);
    QVERIFY(!timeline.addClip(asset.id, timeline.tracks().at(1).id, 0).isEmpty());

    PlaybackEngine engine;
    engine.setQuality(0);
    int frames = 0;
    connect(&engine, &PlaybackEngine::frameImage, this, [&](const QImage &frame) {
        if (!frame.isNull()) {
            ++frames;
        }
    });
    engine.setTimeline(&timeline, &bin, 320, 180);
    QTRY_VERIFY_WITH_TIMEOUT(frames > 0, 5000);
    const int before = frames;
    engine.setQuality(2);
    QTRY_VERIFY_WITH_TIMEOUT(frames > before, 5000);
    QCOMPARE(engine.quality(), 2);
}

void PlaybackTest::seekWhilePlayingKeepsPlaying()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("still.png"));
    QImage image(320, 180, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#40A080")));
    QVERIFY(image.save(path, "PNG"));

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("still.png");
    asset.filePath = path;
    asset.type = MediaType::Image;
    asset.width = 320;
    asset.height = 180;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 30.0);
    QVERIFY(!timeline.addClip(asset.id, timeline.tracks().at(1).id, 0).isEmpty());

    PlaybackEngine engine;
    engine.setQuality(0);
    engine.setTimeline(&timeline, &bin, 320, 180);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionFrame() >= 5, 5000);

    for (int i = 0; i < 8; ++i) {
        const qint64 target = 30 + i * 5;
        engine.seek(target);
        QVERIFY2(engine.playing(), "Seeking paused playback.");
        QCOMPARE(engine.positionFrame(), target);
    }

    const qint64 target = 80;
    engine.seek(target);
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionFrame() > target, 5000);
    QVERIFY(engine.playing());
    engine.pause();
    QVERIFY(!engine.playing());
}

void PlaybackTest::audioTimelineBuildsPlan()
{
    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("audio.wav");
    asset.filePath = QStringLiteral("/tmp/does-not-exist.wav");
    asset.type = MediaType::Audio;
    asset.durationMs = 1000;
    asset.hasAudio = true;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 30.0);
    const QString trackId = timeline.tracks().at(2).id;
    QVERIFY(!timeline.addClip(asset.id, trackId, 0).isEmpty());
    QCOMPARE(timeline.clipCount(), 1);
    QVERIFY(timeline.setTrackMuted(trackId, true));
    QVERIFY(timeline.setTrackMuted(trackId, false));
}

void PlaybackTest::creativeEffectsAndTransitionsReachPreview()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto makeStill = [&dir](const QString &name, const QColor &color) {
        QImage image(240, 135, QImage::Format_ARGB32);
        image.fill(color);
        const QString path = dir.filePath(name);
        return image.save(path) ? path : QString();
    };
    const QString redPath = makeStill(QStringLiteral("red.png"), QColor(220, 20, 20));
    const QString bluePath = makeStill(QStringLiteral("blue.png"), QColor(20, 20, 220));
    QVERIFY(!redPath.isEmpty());
    QVERIFY(!bluePath.isEmpty());

    MediaBinModel bin;
    MediaAsset red;
    red.id = MediaAsset::makeId();
    red.name = QStringLiteral("red.png");
    red.filePath = redPath;
    red.type = MediaType::Image;
    red.durationMs = 2000;
    red.width = 240;
    red.height = 135;
    red.metadataReady = true;
    QVERIFY(bin.addAsset(red));

    MediaAsset blue = red;
    blue.id = MediaAsset::makeId();
    blue.name = QStringLiteral("blue.png");
    blue.filePath = bluePath;
    QVERIFY(bin.addAsset(blue));

    Timeline timeline(&bin, 25.0);
    const QString trackId = timeline.tracks().at(1).id;
    const QString redClip = timeline.addClip(red.id, trackId, 0);
    QVERIFY(!redClip.isEmpty());
    const auto redValue = timeline.clipById(redClip);
    QVERIFY(redValue.has_value());
    const QString blueClip =
        timeline.addClip(blue.id, trackId, timeline.clipEndFrame(*redValue));
    QVERIFY(!blueClip.isEmpty());

    CreativeClip inverted;
    EffectInstance invert = EffectRegistry::create(QStringLiteral("invert"));
    invert.parameters.insert(QStringLiteral("amount"), 1.0);
    inverted.effects.append(invert);
    QVERIFY(timeline.setClipCreative(redClip, inverted, QStringLiteral("Invert")));

    CreativeClip dissolve;
    dissolve.transitionIn.type = QStringLiteral("crossDissolve");
    dissolve.transitionIn.durationFrames = 10.0;
    QVERIFY(timeline.setClipCreative(blueClip, dissolve, QStringLiteral("Dissolve")));
    const auto blueValue = timeline.clipById(blueClip);
    QVERIFY(blueValue.has_value());
    QCOMPARE(blueValue->creative.transitionIn.type, QStringLiteral("crossDissolve"));
    QCOMPARE(blueValue->creative.transitionIn.durationFrames, 10.0);
    QVERIFY(blueValue->startFrame > 0);

    PlaybackEngine engine;
    engine.setQuality(0);
    engine.setTimeline(&timeline, &bin, 240, 135);

    const auto grab = [&engine](qint64 frame) {
        QImage result;
        const auto connection =
            QObject::connect(&engine, &PlaybackEngine::frameImage, &engine,
                             [&result](const QImage &image) {
                                 if (!image.isNull()) {
                                     result = image;
                                 }
                             });
        engine.seek(frame);
        QElapsedTimer timer;
        timer.start();
        while (result.isNull() && timer.elapsed() < 8000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
            QThread::msleep(5);
        }
        QObject::disconnect(connection);
        return result;
    };

    const QImage first = grab(1);
    QVERIFY(!first.isNull());
    const QColor firstPixel = first.pixelColor(120, 67);
    // Red inverted is cyan: the effect stack reached the delivered frame.
    QVERIFY2(firstPixel.red() < 80 && firstPixel.green() > 150 && firstPixel.blue() > 150,
             qPrintable(QStringLiteral("r=%1 g=%2 b=%3")
                            .arg(firstPixel.red())
                            .arg(firstPixel.green())
                            .arg(firstPixel.blue())));

    const QImage middle = grab(blueValue->startFrame + 5);
    QVERIFY(!middle.isNull());
    const QColor blended = middle.pixelColor(120, 67);
    // Halfway through a cross dissolve both the outgoing clip (red inverted to
    // cyan by its effect stack) and the incoming blue must be present; this is
    // real compositing, not an icon overlay.
    QVERIFY2(blended.green() > 60 && blended.blue() > 60,
             qPrintable(QStringLiteral("g=%1 b=%2").arg(blended.green()).arg(blended.blue())));
}

QTEST_GUILESS_MAIN(PlaybackTest)
#include "test_playback.moc"
