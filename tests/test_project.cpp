#include "core/MediaAsset.h"
#include "core/Project.h"
#include "core/ProjectSettings.h"
#include "core/Version.h"
#include "models/MediaBinModel.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QUuid>
#include <QtTest>

using namespace Veyra;

class ProjectTest : public QObject
{
    Q_OBJECT

private slots:
    void createsNewProjectWithDefaults();
    void validatesNames();
    void renamesAndTracksDirtyState();
    void roundTripsThroughJson();
    void preservesUnknownJsonKeys();
    void rejectsInvalidDocuments();
    void validatesTimelineContainer();
};

void ProjectTest::createsNewProjectWithDefaults()
{
    const auto project = Project::createNew(QStringLiteral("My Film"));
    QVERIFY(project != nullptr);
    QCOMPARE(project->name(), QStringLiteral("My Film"));
    QVERIFY(!project->id().isEmpty());
    QCOMPARE(project->settings()->width(), 1080);
    QCOMPARE(project->settings()->height(), 1920);
    QCOMPARE(project->settings()->frameRate(), 30.0);
    QCOMPARE(project->settings()->audioSampleRate(), 48000);
    QCOMPARE(project->mediaCount(), 0);
    QVERIFY(!project->dirty());
    QVERIFY(!project->hasTimelineContent());

    const QJsonObject timeline = project->timeline();
    QCOMPARE(timeline.value(QStringLiteral("version")).toInt(), kTimelineFormatVersion);
    QCOMPARE(timeline.value(QStringLiteral("playheadFrame")).toInt(), 0);
    QVERIFY(timeline.value(QStringLiteral("tracks")).isArray());
    QCOMPARE(timeline.value(QStringLiteral("tracks")).toArray().size(), 3);
    QCOMPARE(project->timelineModel()->trackCount(), 3);
    QCOMPARE(project->timelineModel()->clipCount(), 0);
}

void ProjectTest::validatesNames()
{
    QString error;
    QVERIFY(!Project::validateName(QString(), &error));
    QVERIFY(!error.isEmpty());

    QVERIFY(!Project::validateName(QStringLiteral("   "), &error));
    QVERIFY(!Project::validateName(QStringLiteral("bad/name"), &error));
    QVERIFY(!Project::validateName(QStringLiteral("bad\\name"), &error));
    QVERIFY(!Project::validateName(QString(121, QLatin1Char('a')), &error));

    QVERIFY(Project::validateName(QStringLiteral("A perfectly normal project"), &error));
    QVERIFY(Project::validateName(QString(120, QLatin1Char('a')), &error));
}

void ProjectTest::renamesAndTracksDirtyState()
{
    auto project = Project::createNew(QStringLiteral("First"));
    QSignalSpy dirtySpy(project.get(), &Project::dirtyChanged);
    QSignalSpy nameSpy(project.get(), &Project::nameChanged);

    QString error;
    QVERIFY(!project->setName(QString(), &error));
    QCOMPARE(project->name(), QStringLiteral("First"));
    QVERIFY(!project->dirty());

    QVERIFY(project->setName(QStringLiteral("  Renamed  "), &error));
    QCOMPARE(project->name(), QStringLiteral("Renamed"));
    QCOMPARE(nameSpy.count(), 1);
    QVERIFY(project->dirty());
    QCOMPARE(dirtySpy.count(), 1);

    project->setClean();
    QVERIFY(!project->dirty());
    QCOMPARE(dirtySpy.count(), 2);

    // A no-op rename must not dirty the document again.
    QVERIFY(project->setName(QStringLiteral("Renamed"), &error));
    QVERIFY(!project->dirty());
    QCOMPARE(nameSpy.count(), 1);
}

void ProjectTest::roundTripsThroughJson()
{
    auto project = Project::createNew(QStringLiteral("Round Trip"));
    QString error;
    QVERIFY(project->setSettings(1920, 1080, 59.94, 48000, &error));

    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("clip.mp4");
    asset.filePath = QStringLiteral("/tmp/veyra-does-not-exist.mp4");
    asset.type = MediaType::Video;
    asset.durationMs = 12500;
    asset.width = 1920;
    asset.height = 1080;
    asset.frameRate = 59.94;
    asset.hasAudio = true;
    asset.audioCodec = QStringLiteral("aac");
    asset.audioSampleRate = 48000;
    asset.audioChannels = 2;
    asset.metadataReady = true;
    QVERIFY(project->mediaBin()->addAsset(asset, &error));

    const QString videoTrackId = project->timelineModel()->tracks().at(1).id;
    const QString clipId = project->timelineModel()->addClip(asset.id, videoTrackId, 0);
    QVERIFY(!clipId.isEmpty());

    const QString projectId = project->id();
    const QJsonObject json = project->toJson();
    QCOMPARE(json.value(QStringLiteral("format")).toString(),
             QString::fromLatin1(kProjectFormat));

    const auto loaded = Project::fromJson(json, &error);
    QVERIFY2(loaded != nullptr, qPrintable(error));
    QCOMPARE(loaded->id(), projectId);
    QCOMPARE(loaded->name(), QStringLiteral("Round Trip"));
    QCOMPARE(loaded->settings()->width(), 1920);
    QCOMPARE(loaded->settings()->height(), 1080);
    QCOMPARE(loaded->settings()->frameRate(), 59.94);
    QCOMPARE(loaded->mediaCount(), 1);
    QVERIFY(loaded->hasTimelineContent());
    QVERIFY(!loaded->dirty());

    const auto stored = loaded->mediaBin()->assetById(asset.id);
    QVERIFY(stored.has_value());
    QCOMPARE(stored->name, asset.name);
    QCOMPARE(stored->filePath, asset.filePath);
    QCOMPARE(stored->durationMs, asset.durationMs);
    QCOMPARE(stored->width, asset.width);
    QCOMPARE(stored->height, asset.height);
    QCOMPARE(stored->audioChannels, 2);
    QVERIFY(stored->metadataReady);
    QVERIFY(!stored->fileExists);
}

void ProjectTest::preservesUnknownJsonKeys()
{
    auto project = Project::createNew(QStringLiteral("Extras"));
    QString error;

    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("sound.wav");
    asset.filePath = QStringLiteral("/tmp/veyra-sound.wav");
    asset.type = MediaType::Audio;
    asset.extraFields.insert(QStringLiteral("futureMediaField"), QStringLiteral("media"));
    QVERIFY(project->mediaBin()->addAsset(asset, &error));

    QJsonObject root = project->toJson();
    root.insert(QStringLiteral("futureRootField"), QStringLiteral("root"));

    QJsonObject projectJson = root.value(QStringLiteral("project")).toObject();
    projectJson.insert(QStringLiteral("futureProjectField"), 42);

    QJsonObject settingsJson = projectJson.value(QStringLiteral("settings")).toObject();
    settingsJson.insert(QStringLiteral("futureSettingsField"), true);
    projectJson.insert(QStringLiteral("settings"), settingsJson);

    QJsonArray mediaArray = projectJson.value(QStringLiteral("media")).toArray();
    QJsonObject mediaJson = mediaArray.at(0).toObject();
    mediaJson.insert(QStringLiteral("futureMediaField"), QStringLiteral("media"));
    mediaArray.replace(0, mediaJson);
    projectJson.insert(QStringLiteral("media"), mediaArray);

    QJsonObject timelineJson = projectJson.value(QStringLiteral("timeline")).toObject();
    timelineJson.insert(QStringLiteral("futureTimelineField"), 7);
    projectJson.insert(QStringLiteral("timeline"), timelineJson);

    root.insert(QStringLiteral("project"), projectJson);

    const auto loaded = Project::fromJson(root, &error);
    QVERIFY2(loaded != nullptr, qPrintable(error));
    const QJsonObject saved = loaded->toJson();

    QCOMPARE(saved.value(QStringLiteral("futureRootField")).toString(),
             QStringLiteral("root"));
    const QJsonObject savedProject = saved.value(QStringLiteral("project")).toObject();
    QCOMPARE(savedProject.value(QStringLiteral("futureProjectField")).toInt(), 42);
    QCOMPARE(savedProject.value(QStringLiteral("settings"))
                 .toObject()
                 .value(QStringLiteral("futureSettingsField"))
                 .toBool(),
             true);
    QCOMPARE(savedProject.value(QStringLiteral("media"))
                 .toArray()
                 .at(0)
                 .toObject()
                 .value(QStringLiteral("futureMediaField"))
                 .toString(),
             QStringLiteral("media"));
    QCOMPARE(savedProject.value(QStringLiteral("timeline"))
                 .toObject()
                 .value(QStringLiteral("futureTimelineField"))
                 .toInt(),
             7);
}

void ProjectTest::rejectsInvalidDocuments()
{
    auto project = Project::createNew(QStringLiteral("Valid"));
    const QJsonObject valid = project->toJson();
    QString error;

    QJsonObject wrongFormat = valid;
    wrongFormat.insert(QStringLiteral("format"), QStringLiteral("something-else"));
    QVERIFY(!Project::fromJson(wrongFormat, &error));
    QVERIFY(error.contains(QStringLiteral("not a Veyra project")));

    QJsonObject newerVersion = valid;
    newerVersion.insert(QStringLiteral("version"), kProjectFormatVersion + 1);
    QVERIFY(!Project::fromJson(newerVersion, &error));
    QVERIFY(error.contains(QStringLiteral("newer version")));

    QJsonObject missingProject = valid;
    missingProject.remove(QStringLiteral("project"));
    QVERIFY(!Project::fromJson(missingProject, &error));

    QJsonObject badId = valid;
    QJsonObject badIdProject = badId.value(QStringLiteral("project")).toObject();
    badIdProject.insert(QStringLiteral("id"), QStringLiteral("not-a-uuid"));
    badId.insert(QStringLiteral("project"), badIdProject);
    QVERIFY(!Project::fromJson(badId, &error));
    QVERIFY(error.contains(QStringLiteral("identifier")));

    QJsonObject badSettings = valid;
    QJsonObject badSettingsProject = badSettings.value(QStringLiteral("project")).toObject();
    QJsonObject settings = badSettingsProject.value(QStringLiteral("settings")).toObject();
    settings.insert(QStringLiteral("width"), 1081);
    badSettingsProject.insert(QStringLiteral("settings"), settings);
    badSettings.insert(QStringLiteral("project"), badSettingsProject);
    QVERIFY(!Project::fromJson(badSettings, &error));

    QJsonObject badMedia = valid;
    QJsonObject badMediaProject = badMedia.value(QStringLiteral("project")).toObject();
    badMediaProject.insert(QStringLiteral("media"),
                           QJsonArray{QStringLiteral("not an object")});
    badMedia.insert(QStringLiteral("project"), badMediaProject);
    QVERIFY(!Project::fromJson(badMedia, &error));

    QJsonObject duplicateMedia = valid;
    QJsonObject duplicateProject = duplicateMedia.value(QStringLiteral("project")).toObject();
    QJsonObject entry;
    entry.insert(QStringLiteral("id"), MediaAsset::makeId());
    entry.insert(QStringLiteral("name"), QStringLiteral("same.mp4"));
    entry.insert(QStringLiteral("path"), QStringLiteral("/tmp/same.mp4"));
    entry.insert(QStringLiteral("mediaType"), QStringLiteral("video"));
    duplicateProject.insert(QStringLiteral("media"), QJsonArray{entry, entry});
    duplicateMedia.insert(QStringLiteral("project"), duplicateProject);
    QVERIFY(!Project::fromJson(duplicateMedia, &error));
    QVERIFY(error.contains(QStringLiteral("more than once")));
}

void ProjectTest::validatesTimelineContainer()
{
    auto project = Project::createNew(QStringLiteral("Timeline"));
    QString error;

    QJsonObject malformed;
    malformed.insert(QStringLiteral("tracks"), QStringLiteral("not an array"));
    QVERIFY(!project->setTimeline(malformed, &error));
    QVERIFY(error.contains(QStringLiteral("tracks")));
    QVERIFY(!project->hasTimelineContent());

    QJsonObject withTracks = Project::emptyTimeline();
    const QString trackId = project->timelineModel()->addTrack(TrackKind::Audio,
                                                               QStringLiteral("Dialogue"));
    QVERIFY(!trackId.isEmpty());
    QVERIFY(!project->hasTimelineContent());

    QJsonObject migrated = Project::emptyTimeline();
    migrated.insert(QStringLiteral("version"), 1);
    migrated.insert(QStringLiteral("tracks"), QJsonArray());
    QVERIFY(project->setTimeline(migrated, &error));
    QCOMPARE(project->timelineModel()->trackCount(), 3);

    withTracks.insert(QStringLiteral("tracks"),
                      QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("bad")}}});
    QVERIFY(!project->setTimeline(withTracks, &error));
    QVERIFY(!project->hasTimelineContent());
}

QTEST_GUILESS_MAIN(ProjectTest)
#include "test_project.moc"
