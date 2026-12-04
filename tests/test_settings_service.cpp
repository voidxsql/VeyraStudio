#include "services/SettingsService.h"

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

class SettingsServiceTest : public QObject
{
    Q_OBJECT

private slots:
    void usesSensibleDefaults();
    void persistsValuesAcrossInstances();
    void rejectsUnknownAppearanceValues();
    void resolvesDefaultDirectory();
    void resetsToDefaults();
};

void SettingsServiceTest::usesSensibleDefaults()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService service(new QSettings(temp.filePath(QStringLiteral("defaults.ini")),
                                          QSettings::IniFormat));
    QCOMPARE(service.theme(), QStringLiteral("dark"));
    QCOMPARE(service.uiDensity(), QStringLiteral("comfortable"));
    QCOMPARE(service.defaultProjectDirectory(), SettingsService::systemProjectDirectory());
    QVERIFY(service.reopenLastProject());
    QVERIFY(service.probeMediaMetadata());
    QVERIFY(service.confirmBeforeClosing());
    QVERIFY(service.lastProjectPath().isEmpty());
    QVERIFY(SettingsService::availableThemes().contains(QStringLiteral("midnight")));
    QVERIFY(SettingsService::availableDensities().contains(QStringLiteral("compact")));
}

void SettingsServiceTest::persistsValuesAcrossInstances()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString settingsPath = temp.filePath(QStringLiteral("persist.ini"));
    const QString projectDirectory = temp.filePath(QStringLiteral("projects"));

    {
        SettingsService service(new QSettings(settingsPath, QSettings::IniFormat));
        service.setTheme(QStringLiteral("midnight"));
        service.setUiDensity(QStringLiteral("compact"));
        service.setDefaultProjectDirectory(projectDirectory);
        service.setReopenLastProject(false);
        service.setProbeMediaMetadata(false);
        service.setConfirmBeforeClosing(false);
        service.setLastProjectPath(temp.filePath(QStringLiteral("last.veyra")));
    }

    SettingsService reloaded(new QSettings(settingsPath, QSettings::IniFormat));
    QCOMPARE(reloaded.theme(), QStringLiteral("midnight"));
    QCOMPARE(reloaded.uiDensity(), QStringLiteral("compact"));
    QCOMPARE(reloaded.defaultProjectDirectory(), QDir(projectDirectory).absolutePath());
    QVERIFY(!reloaded.reopenLastProject());
    QVERIFY(!reloaded.probeMediaMetadata());
    QVERIFY(!reloaded.confirmBeforeClosing());
    QCOMPARE(reloaded.lastProjectPath(), temp.filePath(QStringLiteral("last.veyra")));

    // "General" is reserved by the INI backend and gets canonicalised on some
    // Qt builds. Preferences must stay in their own lowercase group so they
    // remain readable after a restart.
    QSettings raw(settingsPath, QSettings::IniFormat);
    const QStringList keys = raw.allKeys();
    QVERIFY(keys.contains(QStringLiteral("preferences/theme")));
    QVERIFY(keys.contains(QStringLiteral("preferences/lastProjectPath")));
    QVERIFY(!keys.contains(QStringLiteral("General/theme")));
}

void SettingsServiceTest::rejectsUnknownAppearanceValues()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService service(new QSettings(temp.filePath(QStringLiteral("guarded.ini")),
                                          QSettings::IniFormat));
    QSignalSpy themeSpy(&service, &SettingsService::themeChanged);
    QSignalSpy densitySpy(&service, &SettingsService::uiDensityChanged);

    service.setTheme(QStringLiteral("neon"));
    QCOMPARE(service.theme(), QStringLiteral("dark"));
    QCOMPARE(themeSpy.count(), 0);

    service.setUiDensity(QStringLiteral("huge"));
    QCOMPARE(service.uiDensity(), QStringLiteral("comfortable"));
    QCOMPARE(densitySpy.count(), 0);

    service.setTheme(QStringLiteral("midnight"));
    QCOMPARE(themeSpy.count(), 1);
    service.setTheme(QStringLiteral("midnight"));
    QCOMPARE(themeSpy.count(), 1);

    service.setUiDensity(QStringLiteral("compact"));
    QCOMPARE(densitySpy.count(), 1);
}

void SettingsServiceTest::resolvesDefaultDirectory()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService service(new QSettings(temp.filePath(QStringLiteral("directory.ini")),
                                          QSettings::IniFormat));
    const QString custom = temp.filePath(QStringLiteral("custom-projects"));
    service.setDefaultProjectDirectory(custom);
    QCOMPARE(service.defaultProjectDirectory(), QDir(custom).absolutePath());

    service.setDefaultProjectDirectory(QString());
    QCOMPARE(service.defaultProjectDirectory(), SettingsService::systemProjectDirectory());
}

void SettingsServiceTest::resetsToDefaults()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    SettingsService service(new QSettings(temp.filePath(QStringLiteral("reset.ini")),
                                          QSettings::IniFormat));
    service.setTheme(QStringLiteral("midnight"));
    service.setUiDensity(QStringLiteral("compact"));
    service.setReopenLastProject(false);
    service.setProbeMediaMetadata(false);
    service.setConfirmBeforeClosing(false);
    service.setDefaultProjectDirectory(temp.filePath(QStringLiteral("somewhere")));

    service.resetToDefaults();
    QCOMPARE(service.theme(), QStringLiteral("dark"));
    QCOMPARE(service.uiDensity(), QStringLiteral("comfortable"));
    QCOMPARE(service.defaultProjectDirectory(), SettingsService::systemProjectDirectory());
    QVERIFY(service.reopenLastProject());
    QVERIFY(service.probeMediaMetadata());
    QVERIFY(service.confirmBeforeClosing());
}

QTEST_GUILESS_MAIN(SettingsServiceTest)
#include "test_settings_service.moc"
