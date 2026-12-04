#include "core/MediaAsset.h"
#include "core/Project.h"
#include "models/MediaBinModel.h"
#include "services/ProjectService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

class ProjectServiceTest : public QObject
{
    Q_OBJECT

private slots:
    void createsAndRejectsDuplicateProjects();
    void savesAndReopensMedia();
    void preservesCurrentProjectOnInvalidFiles();
    void savesAsToANewPath();
    void reportsMissingFiles();
    void suggestsSafeFilePaths();
};

void ProjectServiceTest::createsAndRejectsDuplicateProjects()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    ProjectService service;
    QVERIFY(service.project() != nullptr);
    QVERIFY(!service.hasFilePath());

    const QString target = temp.filePath(QStringLiteral("demo"));
    QVERIFY2(service.createNewProject(QStringLiteral("Demo"), target, 1920, 1080, 60.0,
                                      48000),
             qPrintable(service.lastError()));
    QVERIFY(service.hasFilePath());
    QVERIFY(service.filePath().endsWith(QStringLiteral(".veyra")));
    QVERIFY(QFileInfo::exists(service.filePath()));
    QCOMPARE(service.project()->name(), QStringLiteral("Demo"));
    QCOMPARE(service.project()->settings()->width(), 1920);
    QCOMPARE(service.project()->settings()->height(), 1080);
    QCOMPARE(service.project()->settings()->frameRate(), 60.0);
    QVERIFY(!service.project()->dirty());

    // Recreating at the same path must fail without disturbing the open project.
    QVERIFY(!service.createNewProject(QStringLiteral("Demo"), target, 1080, 1920, 30.0,
                                      48000));
    QVERIFY(service.lastError().contains(QStringLiteral("already exists")));
    QCOMPARE(service.project()->name(), QStringLiteral("Demo"));
    QCOMPARE(service.project()->settings()->width(), 1920);
}

void ProjectServiceTest::savesAndReopensMedia()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    ProjectService service;
    const QString target = temp.filePath(QStringLiteral("media-project"));
    QVERIFY(service.createNewProject(QStringLiteral("Media Project"), target, 1080, 1920,
                                      30.0, 48000));

    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = QStringLiteral("clip.mp4");
    asset.filePath = temp.filePath(QStringLiteral("clip.mp4"));
    asset.type = MediaType::Video;
    asset.durationMs = 5000;
    asset.width = 1920;
    asset.height = 1080;
    asset.frameRate = 30.0;
    QString error;
    QVERIFY2(service.project()->mediaBin()->addAsset(asset, &error), qPrintable(error));
    QVERIFY(service.project()->dirty());

    const QString projectPath = service.filePath();
    QVERIFY2(service.saveProject(), qPrintable(service.lastError()));
    QVERIFY(!service.project()->dirty());
    QVERIFY(QFileInfo::exists(projectPath));
    QVERIFY(QFileInfo(projectPath).size() > 0);

    ProjectService reopened;
    QVERIFY2(reopened.openProject(projectPath), qPrintable(reopened.lastError()));
    QCOMPARE(reopened.filePath(), projectPath);
    QCOMPARE(reopened.project()->name(), QStringLiteral("Media Project"));
    QCOMPARE(reopened.project()->mediaCount(), 1);

    const auto stored = reopened.project()->mediaBin()->assetById(asset.id);
    QVERIFY(stored.has_value());
    QCOMPARE(stored->filePath, asset.filePath);
    QCOMPARE(stored->durationMs, 5000);
    QCOMPARE(static_cast<int>(stored->type), static_cast<int>(MediaType::Video));
}

void ProjectServiceTest::preservesCurrentProjectOnInvalidFiles()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    ProjectService service;
    const QString target = temp.filePath(QStringLiteral("stable"));
    QVERIFY(service.createNewProject(QStringLiteral("Stable"), target, 1080, 1920, 30.0,
                                      48000));

    QFile invalid(temp.filePath(QStringLiteral("invalid.veyra")));
    QVERIFY(invalid.open(QIODevice::WriteOnly));
    invalid.write("{ this is not json");
    invalid.close();

    QVERIFY(!service.openProject(invalid.fileName()));
    QVERIFY(!service.lastError().isEmpty());
    QCOMPARE(service.project()->name(), QStringLiteral("Stable"));

    QFile wrongFormat(temp.filePath(QStringLiteral("wrong.veyra")));
    QVERIFY(wrongFormat.open(QIODevice::WriteOnly));
    wrongFormat.write("{\"format\":\"other\",\"version\":1,\"project\":{}}");
    wrongFormat.close();

    QVERIFY(!service.openProject(wrongFormat.fileName()));
    QVERIFY(service.lastError().contains(QStringLiteral("not a Veyra project")));
    QCOMPARE(service.project()->name(), QStringLiteral("Stable"));
}

void ProjectServiceTest::savesAsToANewPath()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    ProjectService service;
    const QString first = temp.filePath(QStringLiteral("first"));
    QVERIFY(service.createNewProject(QStringLiteral("Save As"), first, 1080, 1920, 30.0,
                                      48000));

    const QString second = temp.filePath(QStringLiteral("copies/second"));
    QVERIFY2(service.saveProjectAs(second), qPrintable(service.lastError()));
    QCOMPARE(service.filePath(), QDir::cleanPath(second + QStringLiteral(".veyra")));
    QVERIFY(QFileInfo::exists(service.filePath()));

    ProjectService reopened;
    QVERIFY2(reopened.openProject(service.filePath()), qPrintable(reopened.lastError()));
    QCOMPARE(reopened.project()->name(), QStringLiteral("Save As"));
}

void ProjectServiceTest::reportsMissingFiles()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    ProjectService service;
    QVERIFY(!service.openProject(temp.filePath(QStringLiteral("missing.veyra"))));
    QVERIFY(service.lastError().contains(QStringLiteral("does not exist")));

    QVERIFY(!service.createNewProject(QString(), temp.filePath(QStringLiteral("bad")),
                                      1080, 1920, 30.0, 48000));
    QVERIFY(!service.lastError().isEmpty());
    QVERIFY(!QFileInfo::exists(temp.filePath(QStringLiteral("bad.veyra"))));
}

void ProjectServiceTest::suggestsSafeFilePaths()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    const QString colon = ProjectService::suggestFilePath(QStringLiteral("My: Project"),
                                                          temp.path());
    QCOMPARE(QFileInfo(colon).fileName(), QStringLiteral("My- Project.veyra"));
    QCOMPARE(QFileInfo(colon).absolutePath(), QFileInfo(temp.path()).absoluteFilePath());

    const QString blank = ProjectService::suggestFilePath(QStringLiteral("   "), temp.path());
    QCOMPARE(QFileInfo(blank).fileName(), QStringLiteral("Untitled Project.veyra"));

    const QString dots = ProjectService::suggestFilePath(QStringLiteral("...name..."),
                                                         temp.path());
    QCOMPARE(QFileInfo(dots).fileName(), QStringLiteral("name.veyra"));
}

QTEST_GUILESS_MAIN(ProjectServiceTest)
#include "test_project_service.moc"
