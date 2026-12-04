#include "models/RecentProjectsModel.h"
#include "services/SettingsService.h"

#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

namespace {

QString touchFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    file.write("project");
    file.close();
    return path;
}

} // namespace

class RecentProjectsModelTest : public QObject
{
    Q_OBJECT

private slots:
    void startsEmpty();
    void insertsMostRecentFirst();
    void deduplicatesAndMovesToFront();
    void reportsMissingFiles();
    void limitsToEightEntries();
    void removesAndClears();
    void persistsAcrossInstances();
};

void RecentProjectsModelTest::startsEmpty()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("recent.ini")),
                                           QSettings::IniFormat));
    RecentProjectsModel model(&settings);
    QCOMPARE(model.count(), 0);
    QCOMPARE(model.rowCount(), 0);
}

void RecentProjectsModelTest::insertsMostRecentFirst()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("recent.ini")),
                                           QSettings::IniFormat));
    RecentProjectsModel model(&settings);

    const QString alpha = touchFile(temp.filePath(QStringLiteral("alpha.veyra")));
    const QString beta = touchFile(temp.filePath(QStringLiteral("beta.veyra")));

    QSignalSpy countSpy(&model, &RecentProjectsModel::countChanged);
    model.addProject(alpha, QStringLiteral("Alpha"));
    QCOMPARE(countSpy.count(), 1);
    model.addProject(beta, QStringLiteral("Beta"));
    QCOMPARE(countSpy.count(), 2);

    QCOMPARE(model.count(), 2);
    QCOMPARE(model.index(0, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("Beta"));
    QCOMPARE(model.index(0, 0).data(RecentProjectsModel::PathRole).toString(), beta);
    QCOMPARE(model.index(1, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("Alpha"));
    QVERIFY(model.index(0, 0).data(RecentProjectsModel::ExistsRole).toBool());
    QVERIFY(!model.index(0, 0).data(RecentProjectsModel::LastOpenedRole).toString().isEmpty());

    // An empty display name falls back to the file stem.
    const QString gamma = touchFile(temp.filePath(QStringLiteral("gamma.veyra")));
    model.addProject(gamma, QString());
    QCOMPARE(model.index(0, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("gamma"));
    QCOMPARE(model.count(), 3);
}

void RecentProjectsModelTest::deduplicatesAndMovesToFront()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("recent.ini")),
                                           QSettings::IniFormat));
    RecentProjectsModel model(&settings);

    const QString alpha = touchFile(temp.filePath(QStringLiteral("alpha.veyra")));
    const QString beta = touchFile(temp.filePath(QStringLiteral("beta.veyra")));
    model.addProject(alpha, QStringLiteral("Alpha"));
    model.addProject(beta, QStringLiteral("Beta"));

    model.addProject(alpha, QStringLiteral("Alpha Renamed"));
    QCOMPARE(model.count(), 2);
    QCOMPARE(model.index(0, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("Alpha Renamed"));
    QCOMPARE(model.index(1, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("Beta"));
}

void RecentProjectsModelTest::reportsMissingFiles()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("recent.ini")),
                                           QSettings::IniFormat));
    RecentProjectsModel model(&settings);

    const QString missing = temp.filePath(QStringLiteral("gone.veyra"));
    model.addProject(missing, QStringLiteral("Gone"));
    QCOMPARE(model.count(), 1);
    QVERIFY(!model.index(0, 0).data(RecentProjectsModel::ExistsRole).toBool());
}

void RecentProjectsModelTest::limitsToEightEntries()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("recent.ini")),
                                           QSettings::IniFormat));
    RecentProjectsModel model(&settings);

    for (int i = 0; i < 10; ++i) {
        const QString path = touchFile(temp.filePath(QStringLiteral("project-%1.veyra").arg(i)));
        model.addProject(path, QStringLiteral("Project %1").arg(i));
    }

    QCOMPARE(model.count(), 8);
    QCOMPARE(model.index(0, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("Project 9"));
    QCOMPARE(model.index(7, 0).data(RecentProjectsModel::NameRole).toString(),
             QStringLiteral("Project 2"));
}

void RecentProjectsModelTest::removesAndClears()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(new QSettings(temp.filePath(QStringLiteral("recent.ini")),
                                           QSettings::IniFormat));
    RecentProjectsModel model(&settings);

    const QString alpha = touchFile(temp.filePath(QStringLiteral("alpha.veyra")));
    const QString beta = touchFile(temp.filePath(QStringLiteral("beta.veyra")));
    model.addProject(alpha, QStringLiteral("Alpha"));
    model.addProject(beta, QStringLiteral("Beta"));

    QSignalSpy countSpy(&model, &RecentProjectsModel::countChanged);
    model.removeProject(alpha);
    QCOMPARE(model.count(), 1);
    QCOMPARE(countSpy.count(), 1);

    model.removeProject(alpha);
    QCOMPARE(countSpy.count(), 1);

    model.clear();
    QCOMPARE(model.count(), 0);
    QCOMPARE(countSpy.count(), 2);
}

void RecentProjectsModelTest::persistsAcrossInstances()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString settingsPath = temp.filePath(QStringLiteral("persist.ini"));
    const QString projectPath = touchFile(temp.filePath(QStringLiteral("kept.veyra")));

    {
        SettingsService settings(new QSettings(settingsPath, QSettings::IniFormat));
        RecentProjectsModel model(&settings);
        model.addProject(projectPath, QStringLiteral("Kept Project"));
        QCOMPARE(model.count(), 1);
    }

    {
        SettingsService settings(new QSettings(settingsPath, QSettings::IniFormat));
        RecentProjectsModel model(&settings);
        QCOMPARE(model.count(), 1);
        QCOMPARE(model.index(0, 0).data(RecentProjectsModel::NameRole).toString(),
                 QStringLiteral("Kept Project"));
        QCOMPARE(model.index(0, 0).data(RecentProjectsModel::PathRole).toString(), projectPath);
    }
}

QTEST_GUILESS_MAIN(RecentProjectsModelTest)
#include "test_recent_projects_model.moc"
