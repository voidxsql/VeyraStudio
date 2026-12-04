#include "core/MediaAsset.h"
#include "models/MediaBinModel.h"
#include "models/MediaFilterModel.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace Veyra;

namespace {

MediaAsset makeAsset(const QString &name, MediaType type = MediaType::Video)
{
    MediaAsset asset;
    asset.id = MediaAsset::makeId();
    asset.name = name;
    asset.filePath = QStringLiteral("/tmp/veyra-test/") + name;
    asset.type = type;
    asset.addedAt = QDateTime::currentDateTimeUtc();
    return asset;
}

} // namespace

class MediaBinModelTest : public QObject
{
    Q_OBJECT

private slots:
    void addsAndExposesAssets();
    void rejectsInvalidAssets();
    void updatesAssets();
    void removesAssets();
    void filtersByNameAndPath();
    void filtersByMediaType();
    void tracksExistingFiles();
};

void MediaBinModelTest::addsAndExposesAssets()
{
    MediaBinModel model;
    QSignalSpy countSpy(&model, &MediaBinModel::countChanged);
    QSignalSpy addedSpy(&model, &MediaBinModel::assetAdded);

    const MediaAsset video = makeAsset(QStringLiteral("Alpha.mp4"));
    const MediaAsset audio = makeAsset(QStringLiteral("Beta.wav"), MediaType::Audio);
    QString error;

    QVERIFY2(model.addAsset(video, &error), qPrintable(error));
    QVERIFY2(model.addAsset(audio, &error), qPrintable(error));
    QCOMPARE(model.count(), 2);
    QCOMPARE(countSpy.count(), 2);
    QCOMPARE(addedSpy.count(), 2);

    const QModelIndex first = model.index(0, 0);
    QCOMPARE(first.data(MediaBinModel::AssetIdRole).toString(), video.id);
    QCOMPARE(first.data(MediaBinModel::NameRole).toString(), QStringLiteral("Alpha.mp4"));
    QCOMPARE(first.data(MediaBinModel::MediaTypeRole).toString(), QStringLiteral("video"));
    QCOMPARE(first.data(MediaBinModel::TypeLabelRole).toString(), QStringLiteral("Video"));
    QCOMPARE(model.index(1, 0).data(MediaBinModel::TypeLabelRole).toString(),
             QStringLiteral("Audio"));

    QCOMPARE(model.indexOfId(video.id), 0);
    QCOMPARE(model.indexOfPath(video.filePath), 0);
    QCOMPARE(model.indexOfId(QStringLiteral("missing")), -1);

    const auto stored = model.assetById(audio.id);
    QVERIFY(stored.has_value());
    QCOMPARE(stored->name, audio.name);

    QVERIFY(!model.index(-1, 0).isValid());
    QVERIFY(!model.index(2, 0).isValid());
}

void MediaBinModelTest::rejectsInvalidAssets()
{
    MediaBinModel model;
    QString error;

    MediaAsset missingId = makeAsset(QStringLiteral("NoId.mp4"));
    missingId.id.clear();
    QVERIFY(!model.addAsset(missingId, &error));
    QVERIFY(!error.isEmpty());

    MediaAsset missingPath = makeAsset(QStringLiteral("NoPath.mp4"));
    missingPath.filePath.clear();
    QVERIFY(!model.addAsset(missingPath, &error));

    const MediaAsset valid = makeAsset(QStringLiteral("Valid.mp4"));
    QVERIFY(model.addAsset(valid, &error));

    QVERIFY(!model.addAsset(valid, &error));
    QVERIFY(error.contains(QStringLiteral("identifier")));
    QCOMPARE(model.count(), 1);
}

void MediaBinModelTest::updatesAssets()
{
    MediaBinModel model;
    QString error;
    MediaAsset asset = makeAsset(QStringLiteral("Update.mp4"));
    QVERIFY(model.addAsset(asset, &error));

    asset.durationMs = 4200;
    asset.width = 1280;
    asset.height = 720;
    asset.frameRate = 29.97;
    asset.hasAudio = true;
    asset.audioCodec = QStringLiteral("aac");
    asset.audioSampleRate = 48000;
    asset.audioChannels = 2;
    asset.metadataReady = true;

    QSignalSpy changedSpy(&model, &QAbstractItemModel::dataChanged);
    QVERIFY(model.updateAsset(asset));
    QCOMPARE(changedSpy.count(), 1);

    const QModelIndex index = model.index(0, 0);
    QCOMPARE(index.data(MediaBinModel::DurationMsRole).toLongLong(), 4200);
    QCOMPARE(index.data(MediaBinModel::WidthRole).toInt(), 1280);
    QCOMPARE(index.data(MediaBinModel::HeightRole).toInt(), 720);
    QCOMPARE(index.data(MediaBinModel::ResolutionLabelRole).toString(),
             QStringLiteral("1280 × 720"));
    QCOMPARE(index.data(MediaBinModel::FrameRateLabelRole).toString(),
             QStringLiteral("29.97 fps"));
    QVERIFY(index.data(MediaBinModel::HasAudioRole).toBool());
    QCOMPARE(index.data(MediaBinModel::AudioLabelRole).toString(),
             QStringLiteral("aac · 48.0 kHz · Stereo"));
    QVERIFY(index.data(MediaBinModel::MetadataReadyRole).toBool());

    MediaAsset unknown = asset;
    unknown.id = QStringLiteral("not-present");
    QVERIFY(!model.updateAsset(unknown));
}

void MediaBinModelTest::removesAssets()
{
    MediaBinModel model;
    QString error;
    const MediaAsset first = makeAsset(QStringLiteral("First.mp4"));
    const MediaAsset second = makeAsset(QStringLiteral("Second.wav"), MediaType::Audio);
    QVERIFY(model.addAsset(first, &error));
    QVERIFY(model.addAsset(second, &error));

    QSignalSpy removedSpy(&model, &MediaBinModel::assetRemoved);
    QVERIFY(model.removeById(first.id));
    QCOMPARE(model.count(), 1);
    QCOMPARE(removedSpy.count(), 1);
    QCOMPARE(removedSpy.at(0).at(0).toString(), first.id);
    QCOMPARE(model.index(0, 0).data(MediaBinModel::NameRole).toString(),
             QStringLiteral("Second.wav"));

    QVERIFY(!model.removeById(first.id));

    QSignalSpy resetSpy(&model, &MediaBinModel::assetsReset);
    model.clear();
    QCOMPARE(model.count(), 0);
    QCOMPARE(resetSpy.count(), 1);

    model.clear();
    QCOMPARE(resetSpy.count(), 1);
}

void MediaBinModelTest::filtersByNameAndPath()
{
    MediaBinModel model;
    MediaFilterModel filter;
    filter.setSourceModel(&model);
    QString error;

    QVERIFY(model.addAsset(makeAsset(QStringLiteral("Opening Shot.mp4")), &error));
    QVERIFY(model.addAsset(makeAsset(QStringLiteral("Ambience.wav"), MediaType::Audio),
                           &error));
    QVERIFY(model.addAsset(makeAsset(QStringLiteral("Insert Shot.mov")), &error));

    QCOMPARE(filter.count(), 3);
    QCOMPARE(filter.filterText(), QString());

    filter.setFilterText(QStringLiteral("shot"));
    QCOMPARE(filter.count(), 2);

    filter.setFilterText(QStringLiteral("ambience"));
    QCOMPARE(filter.count(), 1);
    QCOMPARE(filter.index(0, 0).data(MediaBinModel::NameRole).toString(),
             QStringLiteral("Ambience.wav"));

    filter.setFilterText(QStringLiteral("veyra-test"));
    QCOMPARE(filter.count(), 3);

    filter.setFilterText(QStringLiteral("no-match"));
    QCOMPARE(filter.count(), 0);

    filter.setFilterText(QString());
    QCOMPARE(filter.count(), 3);
}

void MediaBinModelTest::filtersByMediaType()
{
    MediaBinModel model;
    MediaFilterModel filter;
    filter.setSourceModel(&model);
    QString error;

    QVERIFY(model.addAsset(makeAsset(QStringLiteral("Clip A.mp4")), &error));
    QVERIFY(model.addAsset(makeAsset(QStringLiteral("Voice.wav"), MediaType::Audio), &error));
    QVERIFY(model.addAsset(makeAsset(QStringLiteral("Still.png"), MediaType::Image), &error));

    QCOMPARE(filter.count(), 3);
    QCOMPARE(filter.mediaType(), QString());

    QSignalSpy typeSpy(&filter, &MediaFilterModel::mediaTypeChanged);
    filter.setMediaType(QStringLiteral("video"));
    QCOMPARE(typeSpy.count(), 1);
    QCOMPARE(filter.count(), 1);
    QCOMPARE(filter.index(0, 0).data(MediaBinModel::NameRole).toString(),
             QStringLiteral("Clip A.mp4"));

    filter.setMediaType(QStringLiteral("audio"));
    QCOMPARE(filter.count(), 1);
    QCOMPARE(filter.index(0, 0).data(MediaBinModel::NameRole).toString(),
             QStringLiteral("Voice.wav"));

    // Text search and media type combine instead of replacing one another.
    filter.setMediaType(QStringLiteral("video"));
    filter.setFilterText(QStringLiteral("voice"));
    QCOMPARE(filter.count(), 0);

    filter.setMediaType(QString());
    QCOMPARE(filter.count(), 1);
    QCOMPARE(filter.index(0, 0).data(MediaBinModel::NameRole).toString(),
             QStringLiteral("Voice.wav"));

    filter.setFilterText(QString());
    QCOMPARE(filter.count(), 3);
}

void MediaBinModelTest::tracksExistingFiles()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    MediaBinModel model;
    MediaAsset asset = makeAsset(QStringLiteral("Real.mp4"));
    asset.filePath = temp.filePath(QStringLiteral("Real.mp4"));

    QFile file(asset.filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not real media, only a file");
    file.close();

    QString error;
    QVERIFY(model.addAsset(asset, &error));
    QVERIFY(model.index(0, 0).data(MediaBinModel::FileExistsRole).toBool());

    QVERIFY(QFile::remove(asset.filePath));
    QVERIFY(model.updateAsset(asset));
    QVERIFY(!model.index(0, 0).data(MediaBinModel::FileExistsRole).toBool());
}

QTEST_GUILESS_MAIN(MediaBinModelTest)
#include "test_media_bin_model.moc"
