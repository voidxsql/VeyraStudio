#include "MediaBinModel.h"

#include <QFileInfo>

namespace Veyra {

MediaBinModel::MediaBinModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int MediaBinModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : assets_.size();
}

QVariant MediaBinModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= assets_.size()) {
        return {};
    }
    const MediaAsset &asset = assets_.at(index.row());
    switch (role) {
    case AssetIdRole:
        return asset.id;
    case NameRole:
        return asset.name;
    case FilePathRole:
        return asset.filePath;
    case MediaTypeRole:
        return asset.typeKey();
    case TypeLabelRole:
        return asset.typeLabel();
    case DurationMsRole:
        return asset.durationMs;
    case DurationLabelRole:
        return asset.durationLabel();
    case WidthRole:
        return asset.width;
    case HeightRole:
        return asset.height;
    case ResolutionLabelRole:
        return asset.resolutionLabel();
    case FrameRateRole:
        return asset.frameRate;
    case FrameRateLabelRole:
        return asset.frameRateLabel();
    case HasAudioRole:
        return asset.hasAudio;
    case AudioLabelRole:
        return asset.audioLabel();
    case FileSizeRole:
        return asset.fileSize;
    case FileSizeLabelRole:
        return asset.fileSizeLabel();
    case VideoCodecRole:
        return asset.videoCodec;
    case AudioCodecRole:
        return asset.audioCodec;
    case AudioSampleRateRole:
        return asset.audioSampleRate;
    case AudioChannelsRole:
        return asset.audioChannels;
    case MetadataReadyRole:
        return asset.metadataReady;
    case ProbeErrorRole:
        return asset.probeError;
    case FileExistsRole:
        return asset.fileExists;
    case AddedAtRole:
        return asset.addedAt.isValid() ? asset.addedAt.toUTC().toString(Qt::ISODateWithMs)
                                       : QString();
    default:
        return {};
    }
}

QHash<int, QByteArray> MediaBinModel::roleNames() const
{
    return {
        {AssetIdRole, "assetId"},
        {NameRole, "name"},
        {FilePathRole, "filePath"},
        {MediaTypeRole, "mediaType"},
        {TypeLabelRole, "typeLabel"},
        {DurationMsRole, "durationMs"},
        {DurationLabelRole, "durationLabel"},
        {WidthRole, "width"},
        {HeightRole, "height"},
        {ResolutionLabelRole, "resolutionLabel"},
        {FrameRateRole, "frameRate"},
        {FrameRateLabelRole, "frameRateLabel"},
        {HasAudioRole, "hasAudio"},
        {AudioLabelRole, "audioLabel"},
        {FileSizeRole, "fileSize"},
        {FileSizeLabelRole, "fileSizeLabel"},
        {VideoCodecRole, "videoCodec"},
        {AudioCodecRole, "audioCodec"},
        {AudioSampleRateRole, "audioSampleRate"},
        {AudioChannelsRole, "audioChannels"},
        {MetadataReadyRole, "metadataReady"},
        {ProbeErrorRole, "probeError"},
        {FileExistsRole, "fileExists"},
        {AddedAtRole, "addedAt"},
    };
}

int MediaBinModel::indexOfId(const QString &id) const
{
    for (int i = 0; i < assets_.size(); ++i) {
        if (assets_.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

int MediaBinModel::indexOfPath(const QString &filePath) const
{
    const QString normalized = QFileInfo(filePath).absoluteFilePath();
    for (int i = 0; i < assets_.size(); ++i) {
        if (QFileInfo(assets_.at(i).filePath).absoluteFilePath() == normalized) {
            return i;
        }
    }
    return -1;
}

std::optional<MediaAsset> MediaBinModel::assetById(const QString &id) const
{
    const int index = indexOfId(id);
    if (index < 0) {
        return std::nullopt;
    }
    return assets_.at(index);
}

bool MediaBinModel::addAsset(const MediaAsset &asset, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (asset.id.isEmpty()) {
        return fail(QStringLiteral("Media asset is missing its identifier."));
    }
    if (indexOfId(asset.id) >= 0) {
        return fail(QStringLiteral("A media asset with this identifier already exists."));
    }
    if (asset.filePath.isEmpty()) {
        return fail(QStringLiteral("Media asset has no file path."));
    }

    MediaAsset stored = asset;
    stored.fileExists = QFileInfo::exists(stored.filePath);

    const int row = assets_.size();
    beginInsertRows(QModelIndex(), row, row);
    assets_.append(stored);
    endInsertRows();
    emit countChanged();
    emit assetAdded(stored.id);
    return true;
}

bool MediaBinModel::updateAsset(const MediaAsset &asset)
{
    const int row = indexOfId(asset.id);
    if (row < 0) {
        return false;
    }
    MediaAsset stored = asset;
    stored.fileExists = QFileInfo::exists(stored.filePath);
    assets_[row] = stored;
    emit dataChanged(index(row), index(row));
    return true;
}

bool MediaBinModel::removeById(const QString &id)
{
    const int row = indexOfId(id);
    if (row < 0) {
        return false;
    }
    beginRemoveRows(QModelIndex(), row, row);
    const QString removedId = assets_.at(row).id;
    assets_.removeAt(row);
    endRemoveRows();
    emit countChanged();
    emit assetRemoved(removedId);
    return true;
}

void MediaBinModel::clear()
{
    if (assets_.isEmpty()) {
        return;
    }
    beginResetModel();
    assets_.clear();
    endResetModel();
    emit countChanged();
    emit assetsReset();
}

} // namespace Veyra
