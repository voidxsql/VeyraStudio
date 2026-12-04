#include "app/ApplicationController.h"
#include "core/Project.h"
#include "core/ProjectSettings.h"
#include "creative/CreativePresets.h"
#include "creative/CreativeTypes.h"
#include "models/MediaBinModel.h"
#include "models/RecentProjectsModel.h"
#include "services/MediaProbeService.h"
#include "services/ProjectService.h"
#include "services/SettingsService.h"

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>
#include <QtTest>

#include <cmath>

using namespace Veyra;

class ApplicationControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void replacesProjectWithoutDanglingModels();
    void reportsUnsavedProjectAndSaves();
    void importsAndRemovesMediaThroughFacade();
    void refusesToRemoveMediaUsedByClips();
    void preservesTimelineAndRelinksMissingMedia();
    void creativeEffectOperationsAreUndoable();
    void keyframesAndSpeedCurvesThroughFacade();
    void userPresetsThroughFacade();
    void beatMarkersRefreshTimelineSnapping();
    void importsExportsAndTogglesCaptions();
    void addsMusicTrackImmediatelyAfterImport();
};

void ApplicationControllerTest::replacesProjectWithoutDanglingModels()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    QVERIFY(controller.project() != nullptr);
    QSignalSpy projectSpy(&controller, &ApplicationController::projectChanged);

    const QVariantMap first = controller.createProject(
        QStringLiteral("First Project"), temp.filePath(QStringLiteral("first-dir")), 1080, 1920,
        30.0, 48000);
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(),
             qPrintable(first.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.project()->name(), QStringLiteral("First Project"));
    QVERIFY(!controller.dirty());
    QCOMPARE(QFileInfo(controller.filePath()).fileName(),
             QStringLiteral("First Project.veyra"));
    QCOMPARE(QFileInfo(controller.filePath()).absolutePath(),
             QFileInfo(temp.filePath(QStringLiteral("first-dir"))).absoluteFilePath());
    QVERIFY(projectSpy.count() >= 1);

    // Replacing the project destroys the previous document. The controller and
    // the media filter must have switched before that happens.
    const QVariantMap second = controller.createProject(
        QStringLiteral("Second Project"), temp.filePath(QStringLiteral("second-dir")), 1920, 1080,
        60.0, 44100);
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(),
             qPrintable(second.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.project()->name(), QStringLiteral("Second Project"));
    QCOMPARE(controller.project()->settings()->width(), 1920);
    QCOMPARE(controller.project()->settings()->height(), 1080);
    QCOMPARE(QFileInfo(controller.filePath()).fileName(),
             QStringLiteral("Second Project.veyra"));
    QCOMPARE(QFileInfo(controller.filePath()).absolutePath(),
             QFileInfo(temp.filePath(QStringLiteral("second-dir"))).absoluteFilePath());
    QCOMPARE(controller.mediaCount(), 0);
    QCOMPARE(controller.filteredMediaCount(), 0);
    QVERIFY(controller.mediaModel() != nullptr);
    QCOMPARE(controller.mediaModel()->rowCount(), 0);
    QVERIFY(projectSpy.count() >= 2);
}

void ApplicationControllerTest::reportsUnsavedProjectAndSaves()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QVariantMap unsaved = controller.saveProject();
    QVERIFY(!unsaved.value(QStringLiteral("ok")).toBool());
    QVERIFY(unsaved.value(QStringLiteral("needsPath")).toBool());

    const QVariantMap created = controller.createProject(
        QStringLiteral("Savable"), temp.filePath(QStringLiteral("savable")), 1080, 1920, 30.0,
        48000);
    QVERIFY2(created.value(QStringLiteral("ok")).toBool(),
             qPrintable(created.value(QStringLiteral("error")).toString()));

    const QVariantMap saved = controller.saveProject();
    QVERIFY2(saved.value(QStringLiteral("ok")).toBool(),
             qPrintable(saved.value(QStringLiteral("error")).toString()));
    QVERIFY(!controller.dirty());
    QVERIFY(QFile::exists(controller.filePath()));

    const QVariantMap settingsResult =
        controller.updateProjectSettings(QStringLiteral("Renamed"), 1080, 1920, 30.0, 48000);
    QVERIFY(settingsResult.value(QStringLiteral("ok")).toBool());
    QCOMPARE(controller.project()->name(), QStringLiteral("Renamed"));
    QVERIFY(controller.dirty());

    const QVariantMap invalid =
        controller.updateProjectSettings(QStringLiteral("Renamed"), 1081, 1920, 30.0, 48000);
    QVERIFY(!invalid.value(QStringLiteral("ok")).toBool());
    QVERIFY(!invalid.value(QStringLiteral("error")).toString().isEmpty());
    QCOMPARE(controller.project()->settings()->width(), 1080);
}

void ApplicationControllerTest::importsAndRemovesMediaThroughFacade()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QVariantMap created = controller.createProject(
        QStringLiteral("Importer"), temp.filePath(QStringLiteral("importer")), 1080, 1920, 30.0,
        48000);
    QVERIFY(created.value(QStringLiteral("ok")).toBool());

    const QString mediaPath = temp.filePath(QStringLiteral("tone.wav"));
    QFile media(mediaPath);
    QVERIFY(media.open(QIODevice::WriteOnly));
    media.write("not actually audio; probing is disabled for this test");
    media.close();

    QVariantList urls;
    urls.append(QUrl::fromLocalFile(mediaPath));
    const QVariantMap imported = controller.importMedia(urls);
    QCOMPARE(imported.value(QStringLiteral("added")).toInt(), 1);
    QCOMPARE(imported.value(QStringLiteral("failed")).toInt(), 0);
    QCOMPARE(controller.mediaCount(), 1);
    QCOMPARE(controller.filteredMediaCount(), 1);

    const QString assetId =
        controller.mediaModel()->index(0, 0).data(MediaBinModel::AssetIdRole).toString();
    QVERIFY(!assetId.isEmpty());
    const QVariantMap details = controller.mediaDetails(assetId);
    QCOMPARE(details.value(QStringLiteral("id")).toString(), assetId);
    QVERIFY(details.value(QStringLiteral("fileExists")).toBool());
    QVERIFY(details.value(QStringLiteral("probeError"))
                .toString()
                .contains(QStringLiteral("disabled")));

    QVERIFY(controller.removeMedia(assetId));
    QCOMPARE(controller.mediaCount(), 0);
    QVERIFY(controller.mediaDetails(assetId).isEmpty());
    QVERIFY(!controller.removeMedia(assetId));
}

void ApplicationControllerTest::refusesToRemoveMediaUsedByClips()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QVariantMap created = controller.createProject(
        QStringLiteral("Used Media"), temp.filePath(QStringLiteral("used")), 320, 180, 30.0,
        48000);
    QVERIFY(created.value(QStringLiteral("ok")).toBool());

    const QString mediaPath = temp.filePath(QStringLiteral("still.png"));
    QImage image(320, 180, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#8040C0")));
    QVERIFY(image.save(mediaPath, "PNG"));

    QVariantList urls;
    urls.append(QUrl::fromLocalFile(mediaPath));
    const QVariantMap imported = controller.importMedia(urls);
    QCOMPARE(imported.value(QStringLiteral("added")).toInt(), 1);
    const QString assetId = controller.project()->mediaBin()->assets().constFirst().id;

    const QVariantMap added = controller.insertMediaAtPlayhead(assetId);
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(added.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.timelineModel()->clipCount(), 1);

    const QString clipId = added.value(QStringLiteral("clipId")).toString();
    const auto track = controller.timelineModel()->trackById(
        controller.timelineModel()->trackIdForClip(clipId));
    QVERIFY(track.has_value());
    QCOMPARE(track->name, QStringLiteral("Video 1"));

    QVERIFY2(!controller.removeMedia(assetId),
             "Media used by a clip must not be removed silently.");
    QCOMPARE(controller.mediaCount(), 1);
    QVERIFY(controller.project()->mediaBin()->assetById(assetId).has_value());

    QVERIFY(controller.timelineModel()->removeClips({clipId}));
    QVERIFY(controller.removeMedia(assetId));
    QCOMPARE(controller.mediaCount(), 0);
}

void ApplicationControllerTest::preservesTimelineAndRelinksMissingMedia()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QVariantMap created = controller.createProject(
        QStringLiteral("Timeline Project"), temp.filePath(QStringLiteral("timeline")), 320, 180,
        30.0, 48000);
    QVERIFY2(created.value(QStringLiteral("ok")).toBool(),
             qPrintable(created.value(QStringLiteral("error")).toString()));

    const QString firstPath = temp.filePath(QStringLiteral("still.png"));
    QImage first(320, 180, QImage::Format_RGB32);
    first.fill(QColor(QStringLiteral("#3060C0")));
    QVERIFY(first.save(firstPath, "PNG"));

    QVariantList urls;
    urls.append(QUrl::fromLocalFile(firstPath));
    const QVariantMap imported = controller.importMedia(urls);
    QCOMPARE(imported.value(QStringLiteral("added")).toInt(), 1);
    QCOMPARE(controller.mediaCount(), 1);

    const QString assetId =
        controller.project()->mediaBin()->assets().constFirst().id;
    const QString videoTrackId = controller.timelineModel()->tracks().at(1).id;
    const QVariantMap added = controller.addClipAt(assetId, videoTrackId, 15);
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(added.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.timelineModel()->clipCount(), 1);
    QVERIFY(controller.dirty());

    QVERIFY(controller.saveProject().value(QStringLiteral("ok")).toBool());
    const QString projectPath = controller.filePath();
    QVERIFY(!projectPath.isEmpty());

    QVERIFY(QFile::remove(firstPath));
    const QVariantMap reopened = controller.openProjectPath(projectPath);
    QVERIFY2(reopened.value(QStringLiteral("ok")).toBool(),
             qPrintable(reopened.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.timelineModel()->clipCount(), 1);

    const auto missing = controller.project()->mediaBin()->assetById(assetId);
    QVERIFY(missing.has_value());
    QVERIFY(!missing->fileExists);
    const QVariantMap details = controller.mediaDetails(assetId);
    QVERIFY(!details.value(QStringLiteral("fileExists")).toBool());

    const QString wrongPath = temp.filePath(QStringLiteral("wrong-kind.wav"));
    QFile wrong(wrongPath);
    QVERIFY(wrong.open(QIODevice::WriteOnly));
    wrong.write("not the same kind of media");
    wrong.close();
    const QVariantMap wrongKind =
        controller.relinkMedia(assetId, QUrl::fromLocalFile(wrongPath));
    QVERIFY2(!wrongKind.value(QStringLiteral("ok")).toBool(),
             "Relinking an image to audio must be rejected.");

    const QString secondPath = temp.filePath(QStringLiteral("still-relinked.png"));
    QImage second(320, 180, QImage::Format_RGB32);
    second.fill(QColor(QStringLiteral("#30A060")));
    QVERIFY(second.save(secondPath, "PNG"));

    const QVariantMap relinked = controller.relinkMedia(assetId,
                                                        QUrl::fromLocalFile(secondPath));
    QVERIFY2(relinked.value(QStringLiteral("ok")).toBool(),
             qPrintable(relinked.value(QStringLiteral("error")).toString()));
    const auto restored = controller.project()->mediaBin()->assetById(assetId);
    QVERIFY(restored.has_value());
    QVERIFY(restored->fileExists);
    QCOMPARE(restored->filePath, QFileInfo(secondPath).absoluteFilePath());
    QCOMPARE(controller.timelineModel()->clipCount(), 1);
    QVERIFY(controller.timelineModel()->clipById(
                controller.timelineModel()->allClips().constFirst().id).has_value());
}

namespace {

QString makeImageClip(QTemporaryDir &temp, ApplicationController &controller,
                      const QString &label)
{
    const QVariantMap created = controller.createProject(
        label, temp.filePath(label), 320, 180, 30.0, 48000);
    if (!created.value(QStringLiteral("ok")).toBool()) {
        return {};
    }
    const QString stillPath = temp.filePath(label + QStringLiteral("-still.png"));
    QImage image(320, 180, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#4060C0")));
    if (!image.save(stillPath, "PNG")) {
        return {};
    }
    QVariantList urls;
    urls.append(QUrl::fromLocalFile(stillPath));
    if (controller.importMedia(urls).value(QStringLiteral("added")).toInt() != 1) {
        return {};
    }
    const QString assetId = controller.project()->mediaBin()->assets().constFirst().id;
    const QVariantMap added =
        controller.addClipAt(assetId, controller.timelineModel()->tracks().at(1).id, 0);
    return added.value(QStringLiteral("ok")).toBool()
               ? added.value(QStringLiteral("clipId")).toString()
               : QString();
}

QString writeToneWav(const QString &path, int sampleRate = 8000, int milliseconds = 1000)
{
    const int frames = sampleRate * milliseconds / 1000;
    const int dataBytes = frames * 2;
    QByteArray data;
    data.reserve(44 + dataBytes);
    auto append16 = [&data](quint16 value) {
        data.append(static_cast<char>(value & 0xFF));
        data.append(static_cast<char>((value >> 8) & 0xFF));
    };
    auto append32 = [&data](quint32 value) {
        data.append(static_cast<char>(value & 0xFF));
        data.append(static_cast<char>((value >> 8) & 0xFF));
        data.append(static_cast<char>((value >> 16) & 0xFF));
        data.append(static_cast<char>((value >> 24) & 0xFF));
    };
    data.append("RIFF", 4);
    append32(static_cast<quint32>(36 + dataBytes));
    data.append("WAVEfmt ", 8);
    append32(16);
    append16(1); // PCM
    append16(1); // mono
    append32(static_cast<quint32>(sampleRate));
    append32(static_cast<quint32>(sampleRate * 2));
    append16(2);
    append16(16);
    data.append("data", 4);
    append32(static_cast<quint32>(dataBytes));
    for (int i = 0; i < frames; ++i) {
        const double phase = 2.0 * 3.141592653589793 * 440.0 * i / sampleRate;
        const qint16 sample = static_cast<qint16>(std::sin(phase) * 12000.0);
        append16(static_cast<quint16>(sample));
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        return {};
    }
    file.close();
    return path;
}

} // namespace

void ApplicationControllerTest::creativeEffectOperationsAreUndoable()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QString clipId = makeImageClip(temp, controller, QStringLiteral("Effects"));
    QVERIFY(!clipId.isEmpty());

    const auto effects = [&controller, &clipId] {
        return controller.creativeState(clipId)
            .value(QStringLiteral("creative"))
            .toMap()
            .value(QStringLiteral("effects"))
            .toList();
    };

    QVERIFY2(controller.addCreativeEffect(clipId, QStringLiteral("brightness"))
                 .value(QStringLiteral("ok"))
                 .toBool(),
             "Adding a known effect must succeed.");
    QCOMPARE(effects().size(), 1);
    const QString firstId =
        effects().constFirst().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!firstId.isEmpty());
    QVERIFY(!controller.addCreativeEffect(clipId, QStringLiteral("does-not-exist"))
                 .value(QStringLiteral("ok"))
                 .toBool());

    QVERIFY(controller.duplicateCreativeEffect(clipId, firstId)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().size(), 2);
    QVERIFY(effects().at(0).toMap().value(QStringLiteral("id")).toString()
            != effects().at(1).toMap().value(QStringLiteral("id")).toString());

    QVERIFY(controller.moveCreativeEffect(clipId, firstId, 1)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().at(1).toMap().value(QStringLiteral("id")).toString(), firstId);

    QVERIFY(controller.setCreativeEffectParameter(clipId, firstId, QStringLiteral("amount"),
                                                  0.42)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().at(1).toMap().value(QStringLiteral("parameters")).toMap()
                 .value(QStringLiteral("amount"))
                 .toDouble(),
             0.42);
    QVERIFY(controller.resetCreativeEffect(clipId, firstId)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().at(1).toMap().value(QStringLiteral("parameters")).toMap()
                 .value(QStringLiteral("amount"))
                 .toDouble(),
             0.0);

    QVERIFY(controller.setCreativeEffectEnabled(clipId, firstId, false)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().at(1).toMap().value(QStringLiteral("enabled")).toBool(), false);
    QVERIFY(controller.setCreativeEffectEnabled(clipId, firstId, true)
                .value(QStringLiteral("ok"))
                .toBool());

    // Pasting an effect instance keeps the source parameters but always gets a
    // fresh instance id.
    QVariantMap pasted = effects().constFirst().toMap();
    pasted.insert(QStringLiteral("effectId"), QStringLiteral("contrast"));
    QVERIFY(controller.addCreativeEffectInstance(clipId, pasted)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().size(), 3);
    QCOMPARE(effects().at(2).toMap().value(QStringLiteral("effectId")).toString(),
             QStringLiteral("contrast"));
    QVERIFY(effects().at(2).toMap().value(QStringLiteral("id")).toString()
            != effects().constFirst().toMap().value(QStringLiteral("id")).toString());

    QVERIFY(controller.removeCreativeEffect(clipId, firstId)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(effects().size(), 2);

    controller.timelineModel()->undo();
    QCOMPARE(effects().size(), 3);
    controller.timelineModel()->redo();
    QCOMPARE(effects().size(), 2);
}

void ApplicationControllerTest::keyframesAndSpeedCurvesThroughFacade()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QString clipId = makeImageClip(temp, controller, QStringLiteral("Keyframes"));
    QVERIFY(!clipId.isEmpty());

    const QString channel = QStringLiteral("transform.opacity");
    const auto keys = [&controller, &clipId, &channel] {
        return controller.creativeState(clipId)
            .value(QStringLiteral("creative"))
            .toMap()
            .value(QStringLiteral("animations"))
            .toMap()
            .value(channel)
            .toMap()
            .value(QStringLiteral("keys"))
            .toList();
    };

    QVERIFY(controller.setClipKeyframe(clipId, channel, 0.0, 0.0, QStringLiteral("linear"))
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(controller.setClipKeyframe(clipId, channel, 30.0, 1.0,
                                       QStringLiteral("easeInOut"))
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(keys().size(), 2);

    QVERIFY(controller.moveClipKeyframe(clipId, channel, 30.0, 45.0)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(keys().size(), 2);
    QCOMPARE(keys().at(1).toMap().value(QStringLiteral("frame")).toDouble(), 45.0);

    QVERIFY(controller.removeClipKeyframe(clipId, channel, 0.0)
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(keys().size(), 1);

    QVERIFY(controller.clearClipAnimation(clipId, channel)
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(keys().isEmpty());

    // A linear ramp from 1x to 2x averages 1.5x, so a 5 s image clip becomes
    // 100 frames at 30 fps. The duration must come from the real integral.
    QVariantList points;
    points.append(QVariantMap{{QStringLiteral("time"), 0.0},
                              {QStringLiteral("speed"), 1.0},
                              {QStringLiteral("interpolation"), QStringLiteral("linear")}});
    points.append(QVariantMap{{QStringLiteral("time"), 1.0},
                              {QStringLiteral("speed"), 2.0},
                              {QStringLiteral("interpolation"), QStringLiteral("linear")}});
    const QVariantMap curved =
        controller.setClipSpeedCurvePoints(clipId, points, false);
    QVERIFY2(curved.value(QStringLiteral("ok")).toBool(),
             qPrintable(curved.value(QStringLiteral("error")).toString()));
    QCOMPARE(curved.value(QStringLiteral("durationFrames")).toLongLong(), qint64(100));

    const QVariantMap creative =
        controller.creativeState(clipId).value(QStringLiteral("creative")).toMap();
    const QVariantMap speed = creative.value(QStringLiteral("speed")).toMap();
    QVERIFY(speed.value(QStringLiteral("enabled")).toBool());
    QCOMPARE(speed.value(QStringLiteral("points")).toList().size(), 2);
    QCOMPARE(speed.value(QStringLiteral("reverse")).toBool(), false);

    const QVariantMap reversed =
        controller.setClipSpeedCurvePoints(clipId, points, true);
    QVERIFY(reversed.value(QStringLiteral("ok")).toBool());
    QVERIFY(controller.creativeState(clipId)
                .value(QStringLiteral("creative"))
                .toMap()
                .value(QStringLiteral("speed"))
                .toMap()
                .value(QStringLiteral("reverse"))
                .toBool());

    const QVariantMap constant =
        controller.setClipSpeedCurve(clipId, QStringLiteral("constant"), 2.0, false);
    QVERIFY(constant.value(QStringLiteral("ok")).toBool());
    QCOMPARE(constant.value(QStringLiteral("durationFrames")).toLongLong(), qint64(75));

    QVERIFY(!controller.setClipSpeedCurvePoints(clipId, {}, false)
                 .value(QStringLiteral("ok"))
                 .toBool());
}

void ApplicationControllerTest::userPresetsThroughFacade()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QString clipId = makeImageClip(temp, controller, QStringLiteral("Presets"));
    QVERIFY(!clipId.isEmpty());
    QVERIFY(controller.addCreativeEffect(clipId, QStringLiteral("vignette"))
                .value(QStringLiteral("ok"))
                .toBool());
    const QVariantMap creative =
        controller.creativeState(clipId).value(QStringLiteral("creative")).toMap();

    const QString name = QStringLiteral("Facade preset %1")
                             .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    const QVariantMap saved = controller.saveCreativePreset(name, QStringLiteral("user"),
                                                            creative);
    QVERIFY2(saved.value(QStringLiteral("ok")).toBool(),
             qPrintable(saved.value(QStringLiteral("error")).toString()));
    const QString presetId = saved.value(QStringLiteral("presetId")).toString();
    QVERIFY(presetId.startsWith(QLatin1String("user.")));

    bool listed = false;
    for (const QVariant &entry : controller.creativePresets()) {
        if (entry.toMap().value(QStringLiteral("id")).toString() == presetId) {
            listed = true;
            QCOMPARE(entry.toMap().value(QStringLiteral("name")).toString(), name);
        }
    }
    QVERIFY(listed);

    const QString exportPath = temp.filePath(QStringLiteral("facade-preset.json"));
    QVERIFY2(controller.exportCreativePreset(presetId, QUrl::fromLocalFile(exportPath))
                 .value(QStringLiteral("ok"))
                 .toBool(),
             "Exporting a user preset must write a versioned file.");
    QVERIFY(QFile::exists(exportPath));

    QVERIFY(controller.deleteCreativePreset(presetId));

    const QVariantMap imported =
        controller.importCreativePreset(QUrl::fromLocalFile(exportPath));
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(),
             qPrintable(imported.value(QStringLiteral("error")).toString()));
    const QString importedId = imported.value(QStringLiteral("presetId")).toString();
    QVERIFY(!importedId.isEmpty());
    QVERIFY(importedId != presetId);
    QVERIFY(controller.deleteCreativePreset(importedId));

    QVERIFY(!controller.deleteCreativePreset(QStringLiteral("cinematic.tealOrange")));
}

void ApplicationControllerTest::beatMarkersRefreshTimelineSnapping()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QString clipId = makeImageClip(temp, controller, QStringLiteral("Beats"));
    QVERIFY(!clipId.isEmpty());
    const auto clip = controller.timelineModel()->clipById(clipId);
    QVERIFY(clip.has_value());
    QCOMPARE(controller.timelineModel()->clipDurationFrames(*clip), qint64(150));

    BeatAnalysis analysis;
    analysis.assetId = clip->assetId;
    analysis.bpm = 120.0;
    analysis.markers.append(BeatMarker{1'000'000, 1.0, false});
    analysis.markers.append(BeatMarker{3'000'000, 0.8, false});
    QVERIFY(controller.project()->setBeatAnalysis(clip->assetId, analysis));

    // Beat snap frames are refreshed on the next timeline change. Adding an
    // effect is a real edit, so it must also arm the new beat markers.
    QVERIFY(controller.addCreativeEffect(clipId, QStringLiteral("brightness"))
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(controller.timelineModel()->snapFrame(28, 3), qint64(30));
    QCOMPARE(controller.timelineModel()->snapFrame(88, 3), qint64(90));
    QCOMPARE(controller.timelineModel()->snapFrame(60, 3), qint64(60));

    const QVariantMap beats = controller.clipBeats(clipId);
    QCOMPARE(beats.value(QStringLiteral("markers")).toList().size(), 2);
    QCOMPARE(beats.value(QStringLiteral("markers")).toList().at(0).toMap()
                 .value(QStringLiteral("clipFrame"))
                 .toLongLong(),
             qint64(30));
    QCOMPARE(beats.value(QStringLiteral("markers")).toList().at(1).toMap()
                 .value(QStringLiteral("clipFrame"))
                 .toLongLong(),
             qint64(90));
}

void ApplicationControllerTest::importsExportsAndTogglesCaptions()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(false);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QString clipId = makeImageClip(temp, controller, QStringLiteral("Captions"));
    QVERIFY(!clipId.isEmpty());

    const QString srtPath = temp.filePath(QStringLiteral("captions.srt"));
    QFile srt(srtPath);
    QVERIFY(srt.open(QIODevice::WriteOnly));
    srt.write("1\n00:00:00,500 --> 00:00:01,500\nPrimeira\n\n"
              "2\n00:00:02,000 --> 00:00:03,000\nSegunda\n");
    srt.close();

    const QVariantMap imported =
        controller.importCaptions(clipId, QUrl::fromLocalFile(srtPath));
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(),
             qPrintable(imported.value(QStringLiteral("error")).toString()));
    QCOMPARE(imported.value(QStringLiteral("count")).toInt(), 2);

    const auto clip = controller.timelineModel()->clipById(clipId);
    QVERIFY(clip.has_value());
    QCOMPARE(clip->creative.captions.size(), 2);
    QCOMPARE(clip->creative.captions.at(0).startFrame, qint64(15));
    QCOMPARE(clip->creative.captions.at(0).endFrame, qint64(45));
    QVERIFY(clip->creative.captionStyle.enabled);

    QVERIFY(controller.setCaptionsEnabled(clipId, false)
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(!controller.timelineModel()->clipById(clipId)->creative.captionStyle.enabled);

    QVERIFY(controller.updateCaptionCue(clipId, 0, QStringLiteral("Editada"))
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(controller.timelineModel()->clipById(clipId)->creative.captions.at(0).text,
             QStringLiteral("Editada"));

    const QString exportPath = temp.filePath(QStringLiteral("exported.srt"));
    const QVariantMap exported =
        controller.exportCaptions(clipId, QUrl::fromLocalFile(exportPath));
    QVERIFY2(exported.value(QStringLiteral("ok")).toBool(),
             qPrintable(exported.value(QStringLiteral("error")).toString()));
    QFile exportedFile(exportPath);
    QVERIFY(exportedFile.open(QIODevice::ReadOnly));
    const QString exportedText = QString::fromUtf8(exportedFile.readAll());
    QVERIFY(exportedText.contains(QStringLiteral("Editada")));
    QVERIFY(exportedText.contains(QStringLiteral("00:00:00,500 --> 00:00:01,500")));

    QVERIFY(controller.removeCaptionCue(clipId, 1).value(QStringLiteral("ok")).toBool());
    QCOMPARE(controller.timelineModel()->clipById(clipId)->creative.captions.size(), 1);

    QVERIFY(controller.clearCaptions(clipId).value(QStringLiteral("ok")).toBool());
    QVERIFY(controller.timelineModel()->clipById(clipId)->creative.captions.isEmpty());
}

void ApplicationControllerTest::addsMusicTrackImmediatelyAfterImport()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("settings.ini")),
                                           QSettings::IniFormat));
    settings.setProbeMediaMetadata(true);
    ProjectService projects;
    MediaProbeService probes;
    RecentProjectsModel recent(&settings);
    ApplicationController controller(&settings, &projects, &probes, &recent);

    const QVariantMap created = controller.createProject(
        QStringLiteral("Music"), temp.filePath(QStringLiteral("music")), 320, 180, 30.0, 48000);
    QVERIFY(created.value(QStringLiteral("ok")).toBool());

    const QString wavPath = writeToneWav(temp.filePath(QStringLiteral("track.wav")));
    QVERIFY(!wavPath.isEmpty());

    // The metadata probe is asynchronous, so this exercises the synchronous
    // fallback that lets "Add" place the track on the timeline right away.
    const QVariantMap added = controller.addMusicToTimeline(wavPath);
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(added.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.timelineModel()->clipCount(), 1);

    const auto clip = controller.timelineModel()->clipById(
        added.value(QStringLiteral("clipId")).toString());
    QVERIFY(clip.has_value());
    QCOMPARE(controller.timelineModel()->clipDurationFrames(*clip), qint64(30));
    QCOMPARE(controller.timelineModel()->trackKindAt(
                 controller.timelineModel()->trackIndexForId(
                     controller.timelineModel()->trackIdForClip(clip->id))),
             QStringLiteral("audio"));

    const QString secondPath = writeToneWav(temp.filePath(QStringLiteral("track2.wav")));
    QVERIFY(!secondPath.isEmpty());
    const QVariantMap second = controller.addMusicToTimeline(secondPath);
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(),
             qPrintable(second.value(QStringLiteral("error")).toString()));
    QCOMPARE(controller.timelineModel()->clipCount(), 2);
    const auto appended = controller.timelineModel()->clipById(
        second.value(QStringLiteral("clipId")).toString());
    QVERIFY(appended.has_value());
    // The playhead sits inside the first clip, so the second track is
    // appended instead of covering it.
    QCOMPARE(appended->startFrame, qint64(30));
}

QTEST_GUILESS_MAIN(ApplicationControllerTest)
#include "test_application_controller.moc"
