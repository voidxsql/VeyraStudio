#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QList>
#include <QString>

class QSettings;

namespace Veyra {

class SettingsService;

/// Persistent most-recently-used project list, stored in application settings.
class RecentProjectsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        LastOpenedRole,
        ExistsRole,
    };
    Q_ENUM(Roles)

    explicit RecentProjectsModel(SettingsService *settings, QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const { return entries_.size(); }

    Q_INVOKABLE void addProject(const QString &path, const QString &name);
    Q_INVOKABLE void removeProject(const QString &path);
    Q_INVOKABLE void clear();

signals:
    void countChanged();

private:
    struct Entry {
        QString name;
        QString path;
        QDateTime lastOpened;
    };

    void load();
    void persist();
    [[nodiscard]] QSettings *settings() const;

    SettingsService *settingsService_ = nullptr;
    QList<Entry> entries_;
};

} // namespace Veyra
