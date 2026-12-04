#include "MediaFilterModel.h"

#include "MediaBinModel.h"

namespace Veyra {

MediaFilterModel::MediaFilterModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    setFilterCaseSensitivity(Qt::CaseInsensitive);
    setFilterRole(MediaBinModel::NameRole);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void MediaFilterModel::setFilterText(const QString &text)
{
    if (filterText_ == text) {
        return;
    }
    filterText_ = text;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
    emit filterTextChanged();
    emit countChanged();
}

void MediaFilterModel::setMediaType(const QString &type)
{
    const QString normalized = type.trimmed().toLower();
    if (mediaType_ == normalized) {
        return;
    }
    mediaType_ = normalized;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
    emit mediaTypeChanged();
    emit countChanged();
}

void MediaFilterModel::setSourceModel(QAbstractItemModel *sourceModel)
{
    if (this->sourceModel()) {
        disconnect(this->sourceModel(), nullptr, this, nullptr);
    }
    QSortFilterProxyModel::setSourceModel(sourceModel);
    if (sourceModel) {
        connect(sourceModel, &QAbstractItemModel::rowsInserted, this,
                &MediaFilterModel::countChanged);
        connect(sourceModel, &QAbstractItemModel::rowsRemoved, this,
                &MediaFilterModel::countChanged);
        connect(sourceModel, &QAbstractItemModel::modelReset, this,
                &MediaFilterModel::countChanged);
    }
    emit countChanged();
}

bool MediaFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex index =
        sourceModel()->index(sourceRow, 0, sourceParent);

    if (!mediaType_.isEmpty()
        && index.data(MediaBinModel::MediaTypeRole).toString() != mediaType_) {
        return false;
    }

    if (filterText_.trimmed().isEmpty()) {
        return true;
    }
    const QString name = index.data(MediaBinModel::NameRole).toString();
    const QString path = index.data(MediaBinModel::FilePathRole).toString();
    return name.contains(filterText_, Qt::CaseInsensitive)
        || path.contains(filterText_, Qt::CaseInsensitive);
}

} // namespace Veyra
