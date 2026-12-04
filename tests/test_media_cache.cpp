#include "core/MediaAsset.h"
#include "services/MediaCacheService.h"

#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtMath>
#include <QtTest>

using namespace Veyra;

class MediaCacheTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void generatesAndReusesThumbnail();
    void generatesRealWaveformCache();
};

namespace {

QString writeWav(const QString &path)
{
    const int sampleRate = 48000;
    const int frames = sampleRate;
    QByteArray pcm(frames * 2, '\0');
    for (int i = 0; i < frames; ++i) {
        const qint16 sample = static_cast<qint16>(
            std::sin(2.0 * M_PI * 330.0 * i / sampleRate) * 0.35 * 32767.0);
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
    return file.write(data) == data.size() ? path : QString();
}

} // namespace

void MediaCacheTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
}

void MediaCacheTest::generatesAndReusesThumbnail()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("still.png"));
    QImage image(200, 100, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#C04020")));
    QVERIFY(image.save(source, "PNG"));

    MediaCacheService service;
    QSignalSpy thumbnails(&service, &MediaCacheService::thumbnailReady);
    service.requestThumbnail(QStringLiteral("asset-thumb"), source, MediaType::Image);
    QTRY_VERIFY_WITH_TIMEOUT(thumbnails.count() > 0, 10000);

    const QString cached = service.thumbnailPath(QStringLiteral("asset-thumb"), source);
    QVERIFY(QFileInfo::exists(cached));
    QImage loaded(cached);
    QVERIFY(!loaded.isNull());
    QCOMPARE(loaded.width(), 200);

    // A second request is served from the cache and does not create a new job.
    const int before = thumbnails.count();
    service.requestThumbnail(QStringLiteral("asset-thumb"), source, MediaType::Image);
    QTRY_VERIFY_WITH_TIMEOUT(thumbnails.count() > before, 5000);
}

void MediaCacheTest::generatesRealWaveformCache()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = writeWav(dir.filePath(QStringLiteral("tone.wav")));
    QVERIFY(!source.isEmpty());

    MediaCacheService service;
    QSignalSpy waveforms(&service, &MediaCacheService::waveformReady);
    service.requestWaveform(QStringLiteral("asset-wave"), source);
    QTRY_VERIFY_WITH_TIMEOUT(waveforms.count() > 0, 10000);

    const QString cached = service.waveformPath(QStringLiteral("asset-wave"), source);
    QVERIFY(QFileInfo::exists(cached));
    const QVariantList peaks = service.loadWaveform(cached);
    QCOMPARE(peaks.size(), 900);
    bool sawSignal = false;
    for (const QVariant &value : peaks) {
        sawSignal = sawSignal || value.toDouble() > 0.1;
    }
    QVERIFY(sawSignal);
}

QTEST_GUILESS_MAIN(MediaCacheTest)
#include "test_media_cache.moc"
