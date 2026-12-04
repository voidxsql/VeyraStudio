#include "infrastructure/ffmpeg/MediaDecode.h"

#include <QDataStream>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtMath>
#include <QtTest>

using namespace Veyra;

class MediaDecodeTest : public QObject
{
    Q_OBJECT

private slots:
    void imageThumbnailUsesRealPixels();
    void waveformUsesDecodedPcm();
    void videoThumbnailDecodesAFrame();
    void missingFilesFailGracefully();
};

namespace {

QString writeSineWav(const QString &path)
{
    const int sampleRate = 48000;
    const int seconds = 1;
    const int frames = sampleRate * seconds;
    QByteArray pcm;
    pcm.resize(frames * 2);
    for (int i = 0; i < frames; ++i) {
        const double value = std::sin(2.0 * M_PI * 440.0 * i / sampleRate) * 0.5;
        const qint16 sample = static_cast<qint16>(value * 32767.0);
        qToLittleEndian(sample, pcm.data() + i * 2);
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + pcm.size());
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(1) << quint32(sampleRate)
           << quint32(sampleRate * 2) << quint16(2) << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(pcm.size());
    stream.writeRawData(pcm.constData(), pcm.size());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    if (file.write(data) != data.size()) {
        return {};
    }
    return path;
}

QString writePng(const QString &path)
{
    QImage image(320, 180, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#E04030")));
    for (int y = 20; y < 90; ++y) {
        for (int x = 40; x < 280; ++x) {
            image.setPixelColor(x, y, QColor(QStringLiteral("#30C080")));
        }
    }
    return image.save(path, "PNG") ? path : QString();
}

} // namespace

void MediaDecodeTest::imageThumbnailUsesRealPixels()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writePng(dir.filePath(QStringLiteral("still.png")));
    QVERIFY(!path.isEmpty());

    QString error;
    const QImage thumbnail = MediaDecode::imageThumbnail(path, 120, &error);
    QVERIFY2(!thumbnail.isNull(), qPrintable(error));
    QCOMPARE(thumbnail.width(), 120);
    QCOMPARE(thumbnail.height(), 68);
    QVERIFY(thumbnail.pixelColor(60, 28).green() > 100);
}

void MediaDecodeTest::waveformUsesDecodedPcm()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSineWav(dir.filePath(QStringLiteral("tone.wav")));
    QVERIFY(!path.isEmpty());

    QString error;
    const QVector<float> peaks = MediaDecode::waveform(path, 120, &error);
    QVERIFY2(!peaks.isEmpty(), qPrintable(error));
    QCOMPARE(peaks.size(), 120);
    float maximum = 0.0f;
    for (float peak : peaks) {
        QVERIFY(peak >= 0.0f && peak <= 1.0f);
        maximum = std::max(maximum, peak);
    }
    QVERIFY2(maximum > 0.3f, "The waveform did not contain the decoded tone amplitude.");
}

void MediaDecodeTest::videoThumbnailDecodesAFrame()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("clip.mp4"));
    QProcess process;
    process.start(QStringLiteral("ffmpeg"),
                  {QStringLiteral("-y"), QStringLiteral("-hide_banner"),
                   QStringLiteral("-loglevel"), QStringLiteral("error"),
                   QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                   QStringLiteral("testsrc2=size=320x180:rate=25"),
                   QStringLiteral("-t"), QStringLiteral("1.5"), QStringLiteral("-c:v"),
                   QStringLiteral("mpeg4"), QStringLiteral("-q:v"), QStringLiteral("4"),
                   QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path});
    QVERIFY(process.waitForFinished(30000));
    QCOMPARE(process.exitCode(), 0);

    QString error;
    const QImage thumbnail = MediaDecode::videoThumbnail(path, 160, &error);
    QVERIFY2(!thumbnail.isNull(), qPrintable(error));
    QVERIFY(thumbnail.width() <= 160);
    QCOMPARE(thumbnail.height(), thumbnail.width() * 180 / 320);
}

void MediaDecodeTest::missingFilesFailGracefully()
{
    QString error;
    QVERIFY(MediaDecode::videoThumbnail(QStringLiteral("/tmp/veyra-missing.mp4"), 100, &error)
                .isNull());
    QVERIFY(!error.isEmpty());
    QVERIFY(MediaDecode::imageThumbnail(QStringLiteral("/tmp/veyra-missing.png"), 100, &error)
                .isNull());
    QVERIFY(MediaDecode::waveform(QStringLiteral("/tmp/veyra-missing.wav"), 100, &error).isEmpty());
}

QTEST_GUILESS_MAIN(MediaDecodeTest)
#include "test_media_decode.moc"
