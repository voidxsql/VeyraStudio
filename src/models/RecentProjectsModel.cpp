#include "RecentProjectsModel.h"

#include "services/SettingsService.h"

#include <QFileInfo>
#include <QSettings>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>

namespace Veyra {
namespace {

const QString kRecentKey = QStringLiteral("recentProjects");
constexpr int kMaxEntries = 8;

QString normalizedPath(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    return QFileInfo(path).absoluteFilePath();
}

} // namespace

RecentProjectsModel::RecentProjectsModel(SettingsService *settings, QObject *parent)
    : QAbstractListModel(parent)
    , settingsService_(settings)
{
    Q_ASSERT(settingsService_);
    load();
}

QSettings *RecentProjectsModel::settings() const
{
    return settingsService_->settings();
}

int RecentProjectsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : entries_.size();
}

QVariant RecentProjectsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= entries_.size()) {
        return {};
    }
    const Entry &entry = entries_.at(index.row());
    switch (role) {
    case NameRole:
        return entry.name;
    case PathRole:
        return entry.path;
    case LastOpenedRole:
        return entry.lastOpened.isValid() ? entry.lastOpened.toString(Qt::ISODate) : QString();
    case ExistsRole:
        return QFileInfo::exists(entry.path);
    default:
        return {};
    }
}

QHash<int, QByteArray> RecentProjectsModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {PathRole, "path"},
        {LastOpenedRole, "lastOpened"},
        {ExistsRole, "exists"},
    };
}

void RecentProjectsModel::load()
{
    entries_.clear();
    const QVariantList stored = settings()->value(kRecentKey).toList();
    for (const QVariant &value : stored) {
        const QVariantMap map = value.toMap();
        const QString path = normalizedPath(map.value(QStringLiteral("path")).toString());
        const QString name = map.value(QStringLiteral("name")).toString().trimmed();
        if (path.isEmpty() || name.isEmpty()) {
            continue;
        }
        Entry entry;
        entry.path = path;
        entry.name = name;
        entry.lastOpened = QDateTime::fromString(map.value(QStringLiteral("lastOpened")).toString(),
                                                  Qt::ISODate);
        entries_.append(entry);
        if (entries_.size() >= kMaxEntries) {
            break;
        }
    }
}

void RecentProjectsModel::persist()
{
    QVariantList stored;
    stored.reserve(entries_.size());
    for (const Entry &entry : entries_) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), entry.name);
        map.insert(QStringLiteral("path"), entry.path);
        map.insert(QStringLiteral("lastOpened"),
                   entry.lastOpened.isValid() ? entry.lastOpened.toString(Qt::ISODate) : QString());
        stored.append(map);
    }
    settings()->setValue(kRecentKey, stored);
    settings()->sync();
}

void RecentProjectsModel::addProject(const QString &path, const QString &name)
{
    const QString normalized = normalizedPath(path);
    if (normalized.isEmpty()) {
        return;
    }
    const QString displayName = name.trimmed().isEmpty() ? QFileInfo(normalized).completeBaseName()
                                                          : name.trimmed();

    beginResetModel();
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&normalized](const Entry &entry) {
                                      return entry.path == normalized;
                                  }),
                   entries_.end());
    Entry entry;
    entry.name = displayName;
    entry.path = normalized;
    entry.lastOpened = QDateTime::currentDateTimeUtc();
    entries_.prepend(entry);
    while (entries_.size() > kMaxEntries) {
        entries_.removeLast();
    }
    endResetModel();
    persist();
    emit countChanged();
}

void RecentProjectsModel::removeProject(const QString &path)
{
    const QString normalized = normalizedPath(path);
    const auto before = entries_.size();
    beginResetModel();
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&normalized](const Entry &entry) {
                                      return entry.path == normalized;
                                  }),
                   entries_.end());
    endResetModel();
    if (entries_.size() != before) {
        persist();
        emit countChanged();
    }
}

void RecentProjectsModel::clear()
{
    if (entries_.isEmpty()) {
        return;
    }
    beginResetModel();
    entries_.clear();
    endResetModel();
    persist();
    emit countChanged();
}

} // namespace Veyra
