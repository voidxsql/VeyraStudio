#include "core/ProjectSettings.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

using namespace Veyra;

class ProjectSettingsTest : public QObject
{
    Q_OBJECT

private slots:
    void defaults();
    void rejectsInvalidValues();
    void appliesValidValuesAtomically();
    void preservesUnknownJsonKeys();
    void rejectsMalformedJson();
    void computesAspectLabels();
};

void ProjectSettingsTest::defaults()
{
    ProjectSettings settings;
    QCOMPARE(settings.width(), 1080);
    QCOMPARE(settings.height(), 1920);
    QCOMPARE(settings.frameRate(), 30.0);
    QCOMPARE(settings.audioSampleRate(), 48000);
    QCOMPARE(settings.resolutionLabel(), QStringLiteral("1080 × 1920"));
    QCOMPARE(settings.aspectRatioLabel(), QStringLiteral("9:16"));
    QCOMPARE(settings.frameRateLabel(), QStringLiteral("30 fps"));
    QCOMPARE(settings.audioSampleRateLabel(), QStringLiteral("48.0 kHz"));
    QVERIFY(settings.summary().contains(QStringLiteral("1080 × 1920")));
    QVERIFY(settings.summary().contains(QStringLiteral("30 fps")));
    QVERIFY(settings.summary().contains(QStringLiteral("48.0 kHz")));
}

void ProjectSettingsTest::rejectsInvalidValues()
{
    ProjectSettings settings;
    QString error;

    QVERIFY(!settings.apply(15, 1920, 30, 48000, &error));
    QVERIFY(error.contains(QStringLiteral("between 16")));
    QVERIFY(!settings.apply(1081, 1920, 30, 48000, &error));
    QVERIFY(error.contains(QStringLiteral("even")));
    QVERIFY(!settings.apply(1080, 1920, 0.0, 48000, &error));
    QVERIFY(error.contains(QStringLiteral("Frame rate")));
    QVERIFY(!settings.apply(1080, 1920, 30, 7999, &error));
    QVERIFY(error.contains(QStringLiteral("sample rate")));

    // Nothing changed after any of the rejected attempts.
    QCOMPARE(settings.width(), 1080);
    QCOMPARE(settings.height(), 1920);
    QCOMPARE(settings.frameRate(), 30.0);
    QCOMPARE(settings.audioSampleRate(), 48000);
}

void ProjectSettingsTest::appliesValidValuesAtomically()
{
    ProjectSettings settings;
    QSignalSpy changedSpy(&settings, &ProjectSettings::changed);
    QString error;

    QVERIFY(settings.apply(1920, 1080, 60.0, 44100, &error));
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(changedSpy.count(), 1);
    QCOMPARE(settings.width(), 1920);
    QCOMPARE(settings.height(), 1080);
    QCOMPARE(settings.frameRate(), 60.0);
    QCOMPARE(settings.audioSampleRate(), 44100);
    QCOMPARE(settings.aspectRatioLabel(), QStringLiteral("16:9"));

    // Applying identical values is a no-op and emits nothing.
    QVERIFY(settings.apply(1920, 1080, 60.0, 44100, &error));
    QCOMPARE(changedSpy.count(), 1);

    // A rejected update leaves the previous values intact.
    QVERIFY(!settings.apply(1920, 1081, 60.0, 44100, &error));
    QCOMPARE(settings.height(), 1080);
    QCOMPARE(changedSpy.count(), 1);
}

void ProjectSettingsTest::preservesUnknownJsonKeys()
{
    ProjectSettings settings;
    QJsonObject json;
    json.insert(QStringLiteral("width"), 1280);
    json.insert(QStringLiteral("height"), 720);
    json.insert(QStringLiteral("frameRate"), 29.97);
    json.insert(QStringLiteral("audioSampleRate"), 48000);
    json.insert(QStringLiteral("futureCanvasField"), QStringLiteral("kept"));

    QString error;
    QVERIFY2(settings.applyJson(json, &error), qPrintable(error));
    QCOMPARE(settings.width(), 1280);
    QCOMPARE(settings.height(), 720);
    QCOMPARE(settings.frameRate(), 29.97);

    const QJsonObject saved = settings.toJson();
    QCOMPARE(saved.value(QStringLiteral("futureCanvasField")).toString(),
             QStringLiteral("kept"));
}

void ProjectSettingsTest::rejectsMalformedJson()
{
    ProjectSettings settings;
    QString error;

    QVERIFY(!settings.applyJson(QJsonObject(), &error));
    QVERIFY(!error.isEmpty());

    QJsonObject json = settings.toJson();
    json.insert(QStringLiteral("width"), 1080.5);
    QVERIFY(!settings.applyJson(json, &error));
    QVERIFY(error.contains(QStringLiteral("non-integer")));

    json = settings.toJson();
    json.remove(QStringLiteral("frameRate"));
    QVERIFY(!settings.applyJson(json, &error));
    QVERIFY(!error.isEmpty());
}

void ProjectSettingsTest::computesAspectLabels()
{
    ProjectSettings settings;
    QString error;

    QVERIFY(settings.apply(1080, 1080, 30, 48000, &error));
    QCOMPARE(settings.aspectRatioLabel(), QStringLiteral("1:1"));

    QVERIFY(settings.apply(1440, 1080, 30, 48000, &error));
    QCOMPARE(settings.aspectRatioLabel(), QStringLiteral("4:3"));

    QVERIFY(settings.apply(1080, 1350, 30, 48000, &error));
    QCOMPARE(settings.aspectRatioLabel(), QStringLiteral("4:5"));

    QVERIFY(settings.apply(1000, 1500, 30, 48000, &error));
    QCOMPARE(settings.aspectRatioLabel(), QStringLiteral("2:3"));
}

QTEST_GUILESS_MAIN(ProjectSettingsTest)
#include "test_project_settings.moc"
