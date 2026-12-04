#include "infrastructure/ffmpeg/FFmpegProbe.h"

#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

namespace {

QString writeWav(const QString &path, int sampleRate = 8000, int milliseconds = 500)
{
    const int sampleCount = sampleRate * milliseconds / 1000;
    const QByteArray samples(sampleCount * 2, '\0');

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + samples.size());
    stream.writeRawData("WAVE", 4);
    stream.writeRawData("fmt ", 4);
    stream << quint32(16);
    stream << quint16(1); // PCM
    stream << quint16(1); // mono
    stream << quint32(sampleRate);
    stream << quint32(sampleRate * 2); // byte rate
    stream << quint16(2);              // block align
    stream << quint16(16);             // bits per sample
    stream.writeRawData("data", 4);
    stream << quint32(samples.size());
    stream.writeRawData(samples.constData(), samples.size());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(data);
    file.close();
    return path;
}

QString writePng(const QString &path)
{
    const QByteArray encoded =
        QByteArrayLiteral("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk"
                          "YPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==");
    const QByteArray bytes = QByteArray::fromBase64(encoded);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(bytes);
    file.close();
    return path;
}

} // namespace

class FFmpegProbeTest : public QObject
{
    Q_OBJECT

private slots:
    void initializeAndReportVersion();
    void probesAudioMetadata();
    void probesImageMetadata();
    void probesVideoMetadata();
    void reportsUnreadableInput();
};

void FFmpegProbeTest::initializeAndReportVersion()
{
    FFmpegProbe::initialize();
    QVERIFY(!FFmpegProbe::ffmpegVersion().isEmpty());
}

void FFmpegProbeTest::probesAudioMetadata()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = writeWav(temp.filePath(QStringLiteral("tone.wav")));
    QVERIFY(!path.isEmpty());
    QVERIFY(QFileInfo(path).size() > 44);

    const ProbeResult result = FFmpegProbe::probe(path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(static_cast<int>(result.type), static_cast<int>(MediaType::Audio));
    QVERIFY(result.hasAudio);
    QCOMPARE(result.audioSampleRate, 8000);
    QCOMPARE(result.audioChannels, 1);
    QVERIFY(result.audioCodec.contains(QStringLiteral("pcm")));
    QVERIFY(result.videoCodec.isEmpty());
    QCOMPARE(result.width, 0);
    QCOMPARE(result.height, 0);
    QCOMPARE(result.fileSize, QFileInfo(path).size());
    QVERIFY2(result.durationMs >= 450 && result.durationMs <= 550,
             qPrintable(QStringLiteral("duration was %1 ms").arg(result.durationMs)));
}

void FFmpegProbeTest::probesImageMetadata()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = writePng(temp.filePath(QStringLiteral("pixel.png")));
    QVERIFY(!path.isEmpty());

    const ProbeResult result = FFmpegProbe::probe(path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(static_cast<int>(result.type), static_cast<int>(MediaType::Image));
    QCOMPARE(result.width, 1);
    QCOMPARE(result.height, 1);
    QVERIFY(result.videoCodec.contains(QStringLiteral("png")));
    QVERIFY(!result.hasAudio);
    QCOMPARE(result.frameRate, 0.0);
}

void FFmpegProbeTest::probesVideoMetadata()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) {
        QSKIP("The ffmpeg command line tool is not installed; skipping generated video probe.");
    }

    const QString path = temp.filePath(QStringLiteral("generated.avi"));
    QProcess process;
    process.start(ffmpeg, {
                           QStringLiteral("-hide_banner"),
                           QStringLiteral("-v"),
                           QStringLiteral("error"),
                           QStringLiteral("-f"),
                           QStringLiteral("lavfi"),
                           QStringLiteral("-i"),
                           QStringLiteral("testsrc=size=160x90:rate=25"),
                           QStringLiteral("-t"),
                           QStringLiteral("0.4"),
                           QStringLiteral("-c:v"),
                           QStringLiteral("mpeg4"),
                           QStringLiteral("-pix_fmt"),
                           QStringLiteral("yuv420p"),
                           QStringLiteral("-y"),
                           path,
                       });
    QVERIFY(process.waitForFinished(20000));
    if (process.exitCode() != 0 || !QFileInfo::exists(path)) {
        QSKIP(qPrintable(QStringLiteral("ffmpeg could not generate a fixture: %1")
                             .arg(QString::fromLocal8Bit(process.readAllStandardError()))));
    }

    const ProbeResult result = FFmpegProbe::probe(path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(static_cast<int>(result.type), static_cast<int>(MediaType::Video));
    QCOMPARE(result.width, 160);
    QCOMPARE(result.height, 90);
    QVERIFY(result.frameRate >= 20.0 && result.frameRate <= 30.0);
    QVERIFY(result.videoCodec.contains(QStringLiteral("mpeg4")));
    QVERIFY(!result.hasAudio);
    QVERIFY2(result.durationMs >= 250 && result.durationMs <= 700,
             qPrintable(QStringLiteral("duration was %1 ms").arg(result.durationMs)));
}

void FFmpegProbeTest::reportsUnreadableInput()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    const ProbeResult missing = FFmpegProbe::probe(temp.filePath(QStringLiteral("missing.wav")));
    QVERIFY(!missing.ok);
    QVERIFY(!missing.error.isEmpty());

    const QString junkPath = temp.filePath(QStringLiteral("notes.txt"));
    QFile junk(junkPath);
    QVERIFY(junk.open(QIODevice::WriteOnly));
    junk.write("this is not a media container");
    junk.close();

    const ProbeResult junkResult = FFmpegProbe::probe(junkPath);
    QVERIFY(!junkResult.ok);
    QVERIFY(!junkResult.error.isEmpty());
    QCOMPARE(junkResult.fileSize, QFileInfo(junkPath).size());

    const ProbeResult directory = FFmpegProbe::probe(temp.path());
    QVERIFY(!directory.ok);
    QVERIFY(directory.error.contains(QStringLiteral("not a regular file")));
}

QTEST_GUILESS_MAIN(FFmpegProbeTest)
#include "test_ffmpeg_probe.moc"
