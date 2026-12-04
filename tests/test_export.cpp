#include "core/MediaAsset.h"
#include "infrastructure/ffmpeg/FFmpegProbe.h"
#include "infrastructure/ffmpeg/MediaDecode.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"
#include "services/ExportService.h"

#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

class ExportTest : public QObject
{
    Q_OBJECT

private slots:
    void exportsRealTimelineToMp4();
    void exportsPlayheadRange();
    void exportsCompositedOverlay();
    void refusesEmptyTimeline();
};

namespace {

QString makeVideo(const QTemporaryDir &dir)
{
    const QString path = dir.filePath(QStringLiteral("source.mp4"));
    QProcess process;
    process.start(QStringLiteral("ffmpeg"),
                  {QStringLiteral("-y"), QStringLiteral("-hide_banner"),
                   QStringLiteral("-loglevel"), QStringLiteral("error"),
                   QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                   QStringLiteral("testsrc2=size=320x180:rate=25"),
                   QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                   QStringLiteral("sine=frequency=440:duration=1"),
                   QStringLiteral("-t"), QStringLiteral("1"), QStringLiteral("-c:v"),
                   QStringLiteral("mpeg4"), QStringLiteral("-q:v"), QStringLiteral("4"),
                   QStringLiteral("-c:a"), QStringLiteral("aac"), QStringLiteral("-shortest"),
                   QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path});
    if (!process.waitForFinished(30000) || process.exitCode() != 0) {
        return {};
    }
    return path;
}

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
    return {};
}

} // namespace

void ExportTest::exportsRealTimelineToMp4()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = makeVideo(dir);
    QVERIFY2(!source.isEmpty(), "Could not generate the test video.");

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("source.mp4");
    asset.filePath = source;
    asset.type = MediaType::Video;
    asset.durationMs = 1000;
    asset.width = 320;
    asset.height = 180;
    asset.frameRate = 25.0;
    asset.hasAudio = true;
    asset.audioSampleRate = 48'000;
    asset.audioChannels = 2;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 25.0);
    QVERIFY(!timeline.addClip(asset.id, videoTrackId(timeline), 0).isEmpty());

    ExportService service;
    service.setSource(&timeline, &bin);
    QSignalSpy finished(&service, &ExportService::finished);

    const QString output = dir.filePath(QStringLiteral("export.mp4"));
    const QVariantMap result = service.start(
        {{QStringLiteral("outputPath"), output},
         {QStringLiteral("width"), 320},
         {QStringLiteral("height"), 180},
         {QStringLiteral("fps"), 25.0},
         {QStringLiteral("quality"), QStringLiteral("draft")},
         {QStringLiteral("includeAudio"), true},
         {QStringLiteral("startFrame"), 0},
         {QStringLiteral("endFrame"), timeline.durationFrames()}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(result.value(QStringLiteral("error")).toString()));

    QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 120000);
    const QList<QVariant> arguments = finished.takeFirst();
    QVERIFY2(arguments.at(0).toBool(),
             qPrintable(arguments.at(1).toString()));
    QVERIFY(!service.exporting());
    QVERIFY(QFileInfo::exists(output));
    QVERIFY(QFileInfo(output).size() > 1024);

    const ProbeResult probe = FFmpegProbe::probe(output);
    QVERIFY2(probe.ok, qPrintable(probe.error));
    QCOMPARE(probe.width, 320);
    QCOMPARE(probe.height, 180);
    QVERIFY(probe.hasAudio);
    QVERIFY2(probe.durationMs >= 700 && probe.durationMs <= 1400,
             qPrintable(QStringLiteral("Unexpected duration: %1 ms").arg(probe.durationMs)));

    QString error;
    const QImage frame = MediaDecode::videoThumbnail(output, 320, &error);
    QVERIFY2(!frame.isNull(), qPrintable(error));
    qint64 luma = 0;
    int samples = 0;
    for (int y = 0; y < frame.height(); y += 20) {
        for (int x = 0; x < frame.width(); x += 20) {
            luma += qGray(frame.pixel(x, y));
            ++samples;
        }
    }
    QVERIFY(samples > 0);
    QVERIFY2(luma / samples > 8, "The exported frame is black.");
}

void ExportTest::exportsPlayheadRange()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = makeVideo(dir);
    QVERIFY(!source.isEmpty());

    MediaBinModel bin;
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("source.mp4");
    asset.filePath = source;
    asset.type = MediaType::Video;
    asset.durationMs = 1000;
    asset.width = 320;
    asset.height = 180;
    asset.frameRate = 25.0;
    asset.hasAudio = true;
    asset.audioSampleRate = 48'000;
    asset.audioChannels = 2;
    asset.metadataReady = true;
    QVERIFY(bin.addAsset(asset));

    Timeline timeline(&bin, 25.0);
    QVERIFY(!timeline.addClip(asset.id, videoTrackId(timeline), 0).isEmpty());

    ExportService service;
    service.setSource(&timeline, &bin);
    QSignalSpy finished(&service, &ExportService::finished);

    const QString output = dir.filePath(QStringLiteral("range.mp4"));
    const QVariantMap result = service.start(
        {{QStringLiteral("outputPath"), output},
         {QStringLiteral("width"), 320},
         {QStringLiteral("height"), 180},
         {QStringLiteral("fps"), 25.0},
         {QStringLiteral("quality"), QStringLiteral("draft")},
         {QStringLiteral("includeAudio"), true},
         {QStringLiteral("startFrame"), 12},
         {QStringLiteral("endFrame"), 25}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(result.value(QStringLiteral("error")).toString()));

    QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 120000);
    const QList<QVariant> arguments = finished.takeFirst();
    QVERIFY2(arguments.at(0).toBool(), qPrintable(arguments.at(1).toString()));

    const ProbeResult probe = FFmpegProbe::probe(output);
    QVERIFY2(probe.ok, qPrintable(probe.error));
    QVERIFY2(probe.durationMs >= 300 && probe.durationMs <= 900,
             qPrintable(QStringLiteral("Unexpected range duration: %1 ms")
                            .arg(probe.durationMs)));
    QVERIFY(probe.hasAudio);
}

void ExportTest::exportsCompositedOverlay()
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
    QVERIFY(!timeline.addClip(red.id, videoTrackId(timeline), 0).isEmpty());
    const QString overlayTrack = timeline.tracks().constFirst().id;
    const QString overlayClip = timeline.addClip(blue.id, overlayTrack, 0);
    QVERIFY(!overlayClip.isEmpty());

    CreativeClip creative;
    creative.transform.enabled = true;
    creative.transform.scaleX = 0.5;
    creative.transform.scaleY = 0.5;
    QVERIFY(timeline.setClipCreative(overlayClip, creative, QStringLiteral("Transform")));

    ExportService service;
    service.setSource(&timeline, &bin);
    QSignalSpy finished(&service, &ExportService::finished);

    const QString output = dir.filePath(QStringLiteral("composited.mp4"));
    const QVariantMap result = service.start(
        {{QStringLiteral("outputPath"), output},
         {QStringLiteral("width"), 320},
         {QStringLiteral("height"), 180},
         {QStringLiteral("fps"), 30.0},
         {QStringLiteral("quality"), QStringLiteral("draft")},
         {QStringLiteral("includeAudio"), false},
         {QStringLiteral("startFrame"), 0},
         {QStringLiteral("endFrame"), 10}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(result.value(QStringLiteral("error")).toString()));
    QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 120000);
    QVERIFY2(finished.takeFirst().at(0).toBool(), "The composited export failed.");

    QString error;
    const QImage frame = MediaDecode::videoThumbnail(output, 320, &error);
    QVERIFY2(!frame.isNull(), qPrintable(error));
    const QColor center = frame.pixelColor(frame.width() / 2, frame.height() / 2);
    const QColor corner = frame.pixelColor(4, 4);
    QVERIFY2(center.blue() > 180 && center.red() < 80,
             qPrintable(QStringLiteral("Expected blue centre, got %1,%2,%3")
                            .arg(center.red())
                            .arg(center.green())
                            .arg(center.blue())));
    QVERIFY2(corner.red() > 180 && corner.blue() < 80,
             qPrintable(QStringLiteral("Expected red corner, got %1,%2,%3")
                            .arg(corner.red())
                            .arg(corner.green())
                            .arg(corner.blue())));
}

void ExportTest::refusesEmptyTimeline()
{
    MediaBinModel bin;
    Timeline timeline(&bin, 30.0);
    ExportService service;
    service.setSource(&timeline, &bin);
    const QVariantMap result = service.start(
        {{QStringLiteral("outputPath"), QStringLiteral("/tmp/veyra-empty.mp4")},
         {QStringLiteral("width"), 320},
         {QStringLiteral("height"), 180},
         {QStringLiteral("fps"), 30.0}});
    QVERIFY(!result.value(QStringLiteral("ok")).toBool());
    QVERIFY(!result.value(QStringLiteral("error")).toString().isEmpty());
}

QTEST_MAIN(ExportTest)
#include "test_export.moc"
