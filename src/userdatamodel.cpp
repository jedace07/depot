// SPDX-License-Identifier: MPL-2.0

#include "userdatamodel.h"

#include "host.h"
#include "packagemodel.h"

#include <QDir>
#include <QtConcurrentRun>

UserDataModel::UserDataModel(QObject *parent)
    : QAbstractListModel(parent)
{
    // Measuring is disk bound, so a few threads are plenty
    m_pool.setMaxThreadCount(3);
}

int UserDataModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant UserDataModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return e.name;
    case AppIdRole:
        return e.appId;
    case IconRole:
        return e.icon;
    case PathRole:
        return e.path;
    case SizeRole:
        return e.size;
    case SizeTextRole:
        return e.size < 0 ? QString() : Host::formatSize(e.size);
    case InstalledRole:
        return !e.installations.isEmpty();
    case InstallationsRole:
        return e.installations;
    }
    return {};
}

QHash<int, QByteArray> UserDataModel::roleNames() const
{
    return {
        {AppIdRole, "appId"},
        {NameRole, "name"},
        {IconRole, "iconSource"},
        {PathRole, "path"},
        {SizeRole, "size"},
        {SizeTextRole, "sizeText"},
        {InstalledRole, "installed"},
        {InstallationsRole, "installations"},
    };
}

void UserDataModel::reload(const PackageModel &packages, bool remeasure)
{
    const QDir root(Host::userDataRoot());
    const QStringList folders = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name | QDir::IgnoreCase);

    QList<Entry> entries;
    for (const QString &folder : folders) {
        // Depot's own data holds its snapshots, so it is left out to keep them from being trashed here
        if (folder == QLatin1String(DEPOT_APP_ID)) {
            continue;
        }

        Entry entry;
        entry.appId = folder;
        entry.name = folder;
        entry.path = root.filePath(folder);
        for (const Package &p : packages.packages()) {
            if (p.appId != folder || p.isRuntime) {
                continue;
            }
            entry.name = p.name;
            if (entry.icon.isEmpty()) {
                entry.icon = p.icon;
            }
            if (!entry.installations.contains(p.installation)) {
                entry.installations << p.installation;
            }
        }
        entries << entry;
    }

    // Sizes measured before are kept, so a reload only measures folders that are new, unless asked
    // to remeasure everything; even then the old sizes stay shown until the new ones come in
    QHash<QString, qint64> cache;
    for (Entry &entry : entries) {
        entry.size = m_sizes.value(entry.path, -1);
        if (entry.size >= 0) {
            cache.insert(entry.path, entry.size);
        }
    }
    m_sizes = std::move(cache);

    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
    Q_EMIT countChanged();

    const int generation = ++m_generation;
    m_pending = 0;
    for (qsizetype row = 0; row < m_entries.size(); ++row) {
        const Entry &entry = m_entries.at(row);
        if (entry.size >= 0 && !remeasure) {
            continue;
        }
        const bool known = entry.size >= 0;
        if (!known) {
            ++m_pending;
        }
        const QString path = entry.path;
        QtConcurrent::run(&m_pool, &Host::diskUsage, path).then(this, [this, generation, row, path, known](qint64 size) {
            if (generation != m_generation || row >= m_entries.size() || m_entries.at(row).path != path) {
                return;
            }
            m_sizes.insert(path, size);
            if (!known) {
                --m_pending;
            }
            if (m_entries.at(row).size != size) {
                m_entries[row].size = size;
                const QModelIndex idx = index(int(row));
                Q_EMIT dataChanged(idx, idx, {SizeRole, SizeTextRole});
            }
            Q_EMIT sizesChanged();
        });
    }
    Q_EMIT sizesChanged();
}

void UserDataModel::invalidate(const QString &path)
{
    m_sizes.remove(path);
}

qint64 UserDataModel::total(bool installed) const
{
    qint64 sum = 0;
    for (const Entry &e : m_entries) {
        if (e.installations.isEmpty() != installed && e.size > 0) {
            sum += e.size;
        }
    }
    return sum;
}

qint64 UserDataModel::activeSize() const
{
    return total(true);
}

qint64 UserDataModel::leftoverSize() const
{
    return total(false);
}

int UserDataModel::activeCount() const
{
    return int(std::count_if(m_entries.cbegin(), m_entries.cend(), [](const Entry &e) {
        return !e.installations.isEmpty();
    }));
}

int UserDataModel::leftoverCount() const
{
    return int(m_entries.size()) - activeCount();
}

qint64 UserDataModel::sizeOf(const QStringList &paths) const
{
    qint64 sum = 0;
    for (const Entry &e : m_entries) {
        if (paths.contains(e.path) && e.size > 0) {
            sum += e.size;
        }
    }
    return sum;
}

QString UserDataModel::formatSize(qint64 bytes) const
{
    return Host::formatSize(bytes);
}
