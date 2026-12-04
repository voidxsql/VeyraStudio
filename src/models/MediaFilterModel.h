#pragma once

#include <QSortFilterProxyModel>

namespace Veyra {

/// Case-insensitive media-bin search model. Filtering lives in the model layer
/// so the QML view stays a plain ListView.
class MediaFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    Q_PROPERTY(QString mediaType READ mediaType WRITE setMediaType NOTIFY mediaTypeChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit MediaFilterModel(QObject *parent = nullptr);

    [[nodiscard]] QString filterText() const { return filterText_; }
    void setFilterText(const QString &text);

    /// Restricts the bin to one media kind: empty (all), "video", "audio" or
    /// "image". Filtering stays in the model so every library view shares it.
    [[nodiscard]] QString mediaType() const { return mediaType_; }
    void setMediaType(const QString &type);

    [[nodiscard]] int count() const { return rowCount(); }

    void setSourceModel(QAbstractItemModel *sourceModel) override;

signals:
    void filterTextChanged();
    void mediaTypeChanged();
    void countChanged();

protected:
    [[nodiscard]] bool filterAcceptsRow(int sourceRow,
                                        const QModelIndex &sourceParent) const override;

private:
    QString filterText_;
    QString mediaType_;
};

} // namespace Veyra
