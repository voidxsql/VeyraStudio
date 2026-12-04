#include "creative/CreativeTypes.h"
#include "services/CaptionService.h"

#include <QJsonObject>
#include <QtTest>

using namespace Veyra;

class CaptionTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesSubRipIntoFrames();
    void ignoresBrokenBlocks();
    void roundTripsThroughSubRip();
    void clipCaptionsSurviveJson();
};

void CaptionTest::parsesSubRipIntoFrames()
{
    const QString srt = QStringLiteral(
        "1\n"
        "00:00:01,000 --> 00:00:03,500\n"
        "Hello there\n"
        "\n"
        "2\n"
        "00:00:04,000 --> 00:00:06,000\n"
        "Second line\n"
        "with a wrap\n");

    QVector<CaptionCue> cues;
    QString error;
    QVERIFY2(CaptionService::parseSrt(srt, 30.0, &cues, &error), qPrintable(error));
    QCOMPARE(cues.size(), 2);
    QCOMPARE(cues.at(0).startFrame, qint64(30));
    QCOMPARE(cues.at(0).endFrame, qint64(105));
    QCOMPARE(cues.at(0).text, QStringLiteral("Hello there"));
    QCOMPARE(cues.at(1).startFrame, qint64(120));
    QCOMPARE(cues.at(1).endFrame, qint64(180));
    QCOMPARE(cues.at(1).text, QStringLiteral("Second line with a wrap"));
}

void CaptionTest::ignoresBrokenBlocks()
{
    const QString srt = QStringLiteral(
        "not a cue\n"
        "\n"
        "00:00:02,000 --> 00:00:01,000\n"
        "Backwards timing\n"
        "\n"
        "00:00:03,000 --> 00:00:04,000\n"
        "\n"
        "00:00:05,000 --> 00:00:06,000\n"
        "Kept\n");

    QVector<CaptionCue> cues;
    QVERIFY(CaptionService::parseSrt(srt, 25.0, &cues));
    QCOMPARE(cues.size(), 1);
    QCOMPARE(cues.at(0).startFrame, qint64(125));
    QCOMPARE(cues.at(0).text, QStringLiteral("Kept"));
}

void CaptionTest::roundTripsThroughSubRip()
{
    QVector<CaptionCue> cues;
    cues.append({qint64(0), qint64(45), QStringLiteral("First")});
    cues.append({qint64(45), qint64(90), QStringLiteral("Second")});

    const QString srt = CaptionService::toSrt(cues, 30.0);
    QVERIFY(srt.contains(QStringLiteral("00:00:00,000 --> 00:00:01,500")));
    QVERIFY(srt.contains(QStringLiteral("00:00:01,500 --> 00:00:03,000")));

    QVector<CaptionCue> parsed;
    QVERIFY(CaptionService::parseSrt(srt, 30.0, &parsed));
    QCOMPARE(parsed.size(), cues.size());
    for (int i = 0; i < cues.size(); ++i) {
        QCOMPARE(parsed.at(i).startFrame, cues.at(i).startFrame);
        QCOMPARE(parsed.at(i).endFrame, cues.at(i).endFrame);
        QCOMPARE(parsed.at(i).text, cues.at(i).text);
    }
}

void CaptionTest::clipCaptionsSurviveJson()
{
    CreativeClip clip;
    CaptionCue cue;
    cue.startFrame = 12;
    cue.endFrame = 48;
    cue.text = QStringLiteral("Legenda");
    clip.captions.append(cue);
    clip.captionStyle.fontSize = 60;

    const QJsonObject json = clip.toJson();
    const CreativeClip restored = CreativeClip::fromJson(json);
    QCOMPARE(restored.captions.size(), 1);
    QCOMPARE(restored.captions.at(0).startFrame, qint64(12));
    QCOMPARE(restored.captions.at(0).endFrame, qint64(48));
    QCOMPARE(restored.captions.at(0).text, QStringLiteral("Legenda"));
    QCOMPARE(restored.captionStyle.fontSize, 60.0);
}

QTEST_MAIN(CaptionTest)
#include "test_captions.moc"
