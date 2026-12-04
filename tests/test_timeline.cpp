#include "core/MediaAsset.h"
#include "core/Version.h"
#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <memory>
#include <QtTest>

using namespace Veyra;

class TimelineTest : public QObject
{
    Q_OBJECT

private slots:
    void defaultsAndFrameMath();
    void addMoveTrimAndSplit();
    void duplicateAndDelete();
    void serializesAndMigrates();
    void undoAndRedoRestoreModel();
    void rejectsInvalidEdits();
    void snappingUsesRealBoundaries();
    void fpsChangePreservesTimeAndClearsHistory();
    void undoPreservesUnknownFields();
    void trimEndRespectsSourceAtAnySpeed();
    void beatMarkersParticipateInSnapping();
};

namespace {

MediaAsset makeAsset(const QString &id, const QString &path, MediaType type, qint64 durationMs)
{
    MediaAsset asset;
    asset.id = id;
    asset.name = QFileInfo(path).fileName();
    asset.filePath = path;
    asset.type = type;
    asset.durationMs = durationMs;
    asset.metadataReady = true;
    asset.fileSize = 1000;
    asset.frameRate = 30.0;
    return asset;
}

Timeline *makeTimeline(MediaBinModel &bin, const QString &videoId, const QString &audioId)
{
    bin.addAsset(makeAsset(videoId, QStringLiteral("/tmp/clip.mp4"), MediaType::Video, 10'000));
    bin.addAsset(makeAsset(audioId, QStringLiteral("/tmp/music.wav"), MediaType::Audio, 20'000));
    auto *timeline = new Timeline(&bin, 30.0);
    return timeline;
}

} // namespace

void TimelineTest::defaultsAndFrameMath()
{
    MediaBinModel bin;
    Timeline timeline(&bin, 30.0);
    QCOMPARE(timeline.trackCount(), 3);
    QCOMPARE(timeline.clipCount(), 0);
    QCOMPARE(timeline.durationFrames(), 0);
    QCOMPARE(timeline.framesForSourceUs(1'000'000, 1.0), 30);
    QCOMPARE(timeline.framesForSourceUs(1'000'000, 2.0), 15);
    QCOMPARE(timeline.sourceUsForFrames(30, 1.0), 1'000'000);
    QCOMPARE(timeline.timeMsToFrame(1000), 30);
    QCOMPARE(timeline.frameToTimeMs(30), 1000);
    QCOMPARE(timeline.timecode(31), QStringLiteral("00:00:01:01"));
}

void TimelineTest::addMoveTrimAndSplit()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("11111111-1111-1111-1111-111111111111");
    const QString audioId = QStringLiteral("22222222-2222-2222-2222-222222222222");
    std::unique_ptr<Timeline> timeline(makeTimeline(bin, videoId, audioId));

    const auto videoTrack = timeline->tracks().at(1);
    const QString clipId = timeline->addClip(videoId, videoTrack.id, 30);
    QVERIFY(!clipId.isEmpty());
    QCOMPARE(timeline->clipCount(), 1);
    auto clip = timeline->clipById(clipId);
    QVERIFY(clip.has_value());
    QCOMPARE(clip->startFrame, 30);
    QCOMPARE(timeline->clipEndFrame(*clip), 330); // 10 s at 30 fps

    QVERIFY(timeline->moveClips({clipId}, clipId, videoTrack.id, 15));
    clip = timeline->clipById(clipId);
    QCOMPARE(clip->startFrame, 45);

    QVERIFY(timeline->trimClipStart(clipId, 75));
    clip = timeline->clipById(clipId);
    QCOMPARE(clip->startFrame, 75);
    QVERIFY(clip->sourceInUs > 0);
    QCOMPARE(timeline->clipEndFrame(*clip), 345);

    QVERIFY(timeline->trimClipEnd(clipId, 300));
    clip = timeline->clipById(clipId);
    QCOMPARE(timeline->clipEndFrame(*clip), 300);
    QVERIFY(clip->sourceOutUs < 10'000'000);

    const QStringList rightIds = timeline->splitClips({clipId}, 180);
    QCOMPARE(rightIds.size(), 1);
    const auto right = timeline->clipById(rightIds.first());
    QVERIFY(right.has_value());
    QCOMPARE(right->startFrame, 180);
    const auto left = timeline->clipById(clipId);
    QCOMPARE(timeline->clipEndFrame(*left), 180);
    QCOMPARE(left->sourceOutUs, right->sourceInUs);

    // Split segments still reference the same source asset.
    QCOMPARE(left->assetId, right->assetId);
}

void TimelineTest::duplicateAndDelete()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("33333333-3333-3333-3333-333333333333");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("44444444-4444-4444-4444-444444444444")));
    const QString trackId = timeline->tracks().at(0).id;
    const QString clipId = timeline->addClip(videoId, trackId, 0);
    QVERIFY(!clipId.isEmpty());

    const QStringList copies = timeline->duplicateClips({clipId});
    QCOMPARE(copies.size(), 1);
    QCOMPARE(timeline->clipCount(), 2);
    auto copy = timeline->clipById(copies.first());
    const auto original = timeline->clipById(clipId);
    QCOMPARE(copy->startFrame, timeline->clipEndFrame(*original));
    QCOMPARE(copy->assetId, original->assetId);
    QCOMPARE(copy->sourceInUs, original->sourceInUs);

    QVERIFY(timeline->removeClips({clipId}));
    QCOMPARE(timeline->clipCount(), 1);
    QVERIFY(timeline->clipById(copy->id).has_value());
}

void TimelineTest::serializesAndMigrates()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("55555555-5555-5555-5555-555555555555");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("66666666-6666-6666-6666-666666666666")));
    const QString clipId = timeline->addClip(videoId, timeline->tracks().at(1).id, 12);
    timeline->setClipVolume(clipId, 0.4);
    timeline->setPlayheadFrame(99);
    timeline->setViewZoom(140.0);

    const QJsonObject json = timeline->toJson();
    QCOMPARE(json.value(QStringLiteral("version")).toInt(), kTimelineFormatVersion);
    QCOMPARE(json.value(QStringLiteral("tracks")).toArray().size(), 3);

    Timeline restored(&bin, 30.0);
    QString error;
    QVERIFY2(restored.fromJson(json, &error), qPrintable(error));
    QCOMPARE(restored.clipCount(), 1);
    QCOMPARE(restored.playheadFrame(), 99);
    QCOMPARE(restored.viewZoom(), 140.0);
    const auto clip = restored.clipById(clipId);
    QVERIFY(clip.has_value());
    QCOMPARE(clip->volume, 0.4);
    QCOMPARE(clip->startFrame, 12);

    // A Prompt 1 (version 1) timeline container migrates to default tracks.
    QJsonObject legacy;
    legacy.insert(QStringLiteral("version"), 1);
    legacy.insert(QStringLiteral("durationMs"), 0);
    legacy.insert(QStringLiteral("tracks"), QJsonArray());
    Timeline migrated(&bin, 30.0);
    QVERIFY2(migrated.fromJson(legacy, &error), qPrintable(error));
    QCOMPARE(migrated.trackCount(), 3);
    QCOMPARE(migrated.clipCount(), 0);
}

void TimelineTest::undoAndRedoRestoreModel()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("77777777-7777-7777-7777-777777777777");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("88888888-8888-8888-8888-888888888888")));
    const QString trackId = timeline->tracks().at(1).id;
    const QString clipId = timeline->addClip(videoId, trackId, 0);
    QVERIFY(timeline->canUndo());

    QVERIFY(timeline->moveClips({clipId}, clipId, trackId, 90));
    QCOMPARE(timeline->clipById(clipId)->startFrame, 90);
    timeline->undo();
    QCOMPARE(timeline->clipById(clipId)->startFrame, 0);
    QVERIFY(timeline->canRedo());
    timeline->redo();
    QCOMPARE(timeline->clipById(clipId)->startFrame, 90);

    QVERIFY(timeline->setClipVolume(clipId, 0.25));
    timeline->undo();
    QCOMPARE(timeline->clipById(clipId)->volume, 1.0);

    QVERIFY(timeline->removeClips({clipId}));
    QCOMPARE(timeline->clipCount(), 0);
    timeline->undo();
    QCOMPARE(timeline->clipCount(), 1);
    QVERIFY(timeline->clipById(clipId).has_value());
}

void TimelineTest::rejectsInvalidEdits()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("99999999-9999-9999-9999-999999999999");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa")));
    const QString trackId = timeline->tracks().at(1).id;
    const QString clipId = timeline->addClip(videoId, trackId, 0);
    QVERIFY(!clipId.isEmpty());

    QVERIFY(!timeline->moveClips({clipId}, clipId, timeline->tracks().at(2).id, 0)); // audio track
    QVERIFY(!timeline->trimClipStart(clipId, 100'000)); // past the clip end
    QVERIFY(!timeline->trimClipEnd(clipId, -5));
    QVERIFY(!timeline->setClipVolume(clipId, -1.0));
    QVERIFY(!timeline->setClipVolume(clipId, 10.0));
    QVERIFY(!timeline->setClipSpeed(clipId, 0.0));
    QVERIFY(timeline->addClip(QStringLiteral("missing-asset"), trackId, 0).isEmpty());

    // Locked tracks reject destructive edits.
    QVERIFY(timeline->setTrackLocked(trackId, true));
    QVERIFY(!timeline->trimClipEnd(clipId, 100));
    QVERIFY(!timeline->removeClips({clipId}));
    QVERIFY(timeline->setTrackLocked(trackId, false));

    const auto clip = timeline->clipById(clipId);
    QVERIFY(clip->sourceOutUs > clip->sourceInUs);
    QVERIFY(timeline->clipDurationFrames(*clip) >= 1);
}

void TimelineTest::snappingUsesRealBoundaries()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("cccccccc-cccc-cccc-cccc-cccccccccccc")));
    const QString trackId = timeline->tracks().at(1).id;
    const QString clipId = timeline->addClip(videoId, trackId, 100);
    timeline->setPlayheadFrame(250);

    QCOMPARE(timeline->snapFrame(103, 5, {}), 100);
    QCOMPARE(timeline->snapFrame(247, 5, {clipId}), 250);
    QCOMPARE(timeline->snapFrame(3, 5, {}), 0);
    QCOMPARE(timeline->snapFrame(120, 5, {clipId}), 120);
}

void TimelineTest::fpsChangePreservesTimeAndClearsHistory()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("dddddddd-dddd-dddd-dddd-dddddddddddd");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("eeeeeeee-eeee-eeee-eeee-eeeeeeeeeeee")));
    const QString trackId = timeline->tracks().at(1).id;
    const QString clipId = timeline->addClip(videoId, trackId, 60); // 2 s at 30 fps
    QVERIFY(!clipId.isEmpty());
    timeline->setPlayheadFrame(90); // 3 s
    QVERIFY(timeline->canUndo());

    timeline->setFps(60.0);
    QCOMPARE(timeline->fps(), 60.0);
    auto clip = timeline->clipById(clipId);
    QVERIFY(clip.has_value());
    QCOMPARE(clip->startFrame, qint64(120)); // still 2 s
    QCOMPARE(timeline->clipEndFrame(*clip), qint64(720)); // still 12 s
    QCOMPARE(timeline->playheadFrame(), qint64(180)); // still 3 s
    QVERIFY2(!timeline->canUndo(), "Frame-rate changes must clear stale snapshots.");
    QVERIFY(!timeline->canRedo());

    timeline->setFps(30.0);
    clip = timeline->clipById(clipId);
    QCOMPARE(clip->startFrame, qint64(60));
    QCOMPARE(timeline->clipEndFrame(*clip), qint64(360));
    QCOMPARE(timeline->playheadFrame(), qint64(90));
}

void TimelineTest::undoPreservesUnknownFields()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("abababab-abab-abab-abab-abababababab");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("cdcdcdcd-cdcd-cdcd-cdcd-cdcdcdcdcdcd")));
    const QString trackId = timeline->tracks().at(1).id;
    const QString clipId = timeline->addClip(videoId, trackId, 0);
    QVERIFY(!clipId.isEmpty());

    QJsonObject json = timeline->toJson();
    QJsonArray tracks = json.value(QStringLiteral("tracks")).toArray();
    QJsonObject track = tracks.at(1).toObject();
    track.insert(QStringLiteral("trackExtension"),
                 QJsonObject{{QStringLiteral("colour"), QStringLiteral("violet")}});
    QJsonArray clips = track.value(QStringLiteral("clips")).toArray();
    QJsonObject clip = clips.at(0).toObject();
    clip.insert(QStringLiteral("clipExtension"), 42);
    clips.replace(0, clip);
    track.insert(QStringLiteral("clips"), clips);
    tracks.replace(1, track);
    json.insert(QStringLiteral("tracks"), tracks);
    json.insert(QStringLiteral("timelineExtension"), true);

    Timeline restored(&bin, 30.0);
    QString error;
    QVERIFY2(restored.fromJson(json, &error), qPrintable(error));
    QVERIFY(restored.moveClips({clipId}, clipId, trackId, 30));
    restored.undo();

    const QJsonObject after = restored.toJson();
    QVERIFY(after.value(QStringLiteral("timelineExtension")).toBool());
    const QJsonArray afterTracks = after.value(QStringLiteral("tracks")).toArray();
    const QJsonObject afterTrack = afterTracks.at(1).toObject();
    QCOMPARE(afterTrack.value(QStringLiteral("trackExtension"))
                 .toObject()
                 .value(QStringLiteral("colour"))
                 .toString(),
             QStringLiteral("violet"));
    const QJsonObject afterClip =
        afterTrack.value(QStringLiteral("clips")).toArray().at(0).toObject();
    QCOMPARE(afterClip.value(QStringLiteral("clipExtension")).toInt(), 42);
    QCOMPARE(afterClip.value(QStringLiteral("startFrame")).toDouble(), 0.0);
}

void TimelineTest::trimEndRespectsSourceAtAnySpeed()
{
    MediaBinModel bin;
    const QString videoId = QStringLiteral("fefefefe-fefe-fefe-fefe-fefefefefefe");
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, videoId, QStringLiteral("12121212-1212-1212-1212-121212121212")));
    const QString trackId = timeline->tracks().at(1).id;
    const QString clipId = timeline->addClip(videoId, trackId, 0);
    QVERIFY(!clipId.isEmpty());

    QVERIFY(timeline->setClipSpeed(clipId, 0.5));
    QCOMPARE(timeline->clipDurationFrames(*timeline->clipById(clipId)), qint64(600));
    // 900 frames would need more than the 10 s source at half speed.
    QVERIFY(timeline->trimClipEnd(clipId, 900));
    auto clip = timeline->clipById(clipId);
    QCOMPARE(timeline->clipEndFrame(*clip), qint64(600));
    QVERIFY(clip->sourceOutUs <= 10'000'000);

    QVERIFY(timeline->setClipSpeed(clipId, 2.0));
    QCOMPARE(timeline->clipDurationFrames(*timeline->clipById(clipId)), qint64(150));
    QVERIFY(timeline->trimClipEnd(clipId, 1000));
    QCOMPARE(timeline->clipEndFrame(*timeline->clipById(clipId)), qint64(150));

    const QString ranged =
        timeline->addClipRange(videoId, trackId, 0, 0, 20'000'000, 1.0);
    QVERIFY(!ranged.isEmpty());
    const auto rangedClip = timeline->clipById(ranged);
    QVERIFY(rangedClip.has_value());
    QCOMPARE(rangedClip->sourceOutUs, qint64(10'000'000));
    QCOMPARE(timeline->clipDurationFrames(*rangedClip), qint64(300));
}

void TimelineTest::beatMarkersParticipateInSnapping()
{
    MediaBinModel bin;
    std::unique_ptr<Timeline> timeline(
        makeTimeline(bin, QStringLiteral("13131313-1313-1313-1313-131313131313"),
                     QStringLiteral("14141414-1414-1414-1414-141414141414")));
    timeline->setBeatSnapFrames({30, 137});
    QCOMPARE(timeline->snapFrame(28, 3), qint64(30));
    QCOMPARE(timeline->snapFrame(140, 4), qint64(137));
    QCOMPARE(timeline->snapFrame(80, 3), qint64(80));
}

QTEST_GUILESS_MAIN(TimelineTest)
#include "test_timeline.moc"
