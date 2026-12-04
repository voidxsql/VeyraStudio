#pragma once

#include "core/MediaAsset.h"

#include <QAbstractListModel>
#include <QList>

#include <optional>

namespace Veyra {

/// The project's media bin. This is the authoritative list of imported media
/// assets; views consume it directly or through MediaFilterModel.
class MediaBinModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        AssetIdRole = Qt::UserRole + 1,
        NameRole,
        FilePathRole,
        MediaTypeRole,
        TypeLabelRole,
        DurationMsRole,
        DurationLabelRole,
        WidthRole,
        HeightRole,
        ResolutionLabelRole,
        FrameRateRole,
        FrameRateLabelRole,
        HasAudioRole,
        AudioLabelRole,
        FileSizeRole,
        FileSizeLabelRole,
        VideoCodecRole,
        AudioCodecRole,
        AudioSampleRateRole,
        AudioChannelsRole,
        MetadataReadyRole,
        ProbeErrorRole,
        FileExistsRole,
        AddedAtRole,
    };
    Q_ENUM(Roles)

    explicit MediaBinModel(QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return assets_.size(); }
    [[nodiscard]] const QList<MediaAsset> &assets() const { return assets_; }

    bool addAsset(const MediaAsset &asset, QString *error = nullptr);
    bool updateAsset(const MediaAsset &asset);
    bool removeById(const QString &id);
    void clear();

    [[nodiscard]] int indexOfId(const QString &id) const;
    [[nodiscard]] int indexOfPath(const QString &filePath) const;
    [[nodiscard]] std::optional<MediaAsset> assetById(const QString &id) const;

signals:
    void countChanged();
    void assetAdded(const QString &id);
    void assetRemoved(const QString &id);
    void assetsReset();

private:
    QList<MediaAsset> assets_;
};

} // namespace Veyra
