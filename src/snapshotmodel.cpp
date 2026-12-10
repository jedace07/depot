// SPDX-License-Identifier: MPL-2.0

#include "snapshotmodel.h"

#include "host.h"
#include "packagemodel.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace Snapshots
{
QString root()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/snapshots");
}

QString warehouseRoot()
{
    return Host::userDataRoot() + QStringLiteral("/io.github.flattool.Warehouse/data/Snapshots");
}

static QString infoPath(const QString &archivePath)
{
    QString path = archivePath;
    path.chop(int(qstrlen(".tar.zst")));
    return path + QStringLiteral(".json");
}

static QStringList archives(const QString &folder)
{
    return QDir(folder).entryList({QStringLiteral("*.tar.zst")}, QDir::Files, QDir::Name);
}

QHash<QString, int> counts()
{
    QHash<QString, int> result;
    for (const QString &base : {root(), warehouseRoot()}) {
        const QDir dir(base);
        for (const QString &appId : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const auto found = int(archives(dir.filePath(appId)).size());
            if (found > 0) {
                result[appId] += found;
            }
        }
    }
    return result;
}

bool writeInfo(const QString &archivePath, const QString &name)
{
    QFile file(infoPath(archivePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const QJsonObject info{
        {QStringLiteral("snapshot_version"), 1},
        {QStringLiteral("name"), name},
    };
    return file.write(QJsonDocument(info).toJson()) > 0;
}
}

int SnapshotModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant SnapshotModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return e.name;
    case PathRole:
        return e.path;
    case DateRole:
        return e.date;
    case VersionRole:
        return e.version;
    case SizeRole:
        return e.size;
    case SizeTextRole:
        return Host::formatSize(e.size);
    case FromWarehouseRole:
        return e.fromWarehouse;
    }
    return {};
}

QHash<int, QByteArray> SnapshotModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {PathRole, "path"},
        {DateRole, "date"},
        {VersionRole, "version"},
        {SizeRole, "size"},
        {SizeTextRole, "sizeText"},
        {FromWarehouseRole, "fromWarehouse"},
    };
}

void SnapshotModel::setAppId(const QString &appId)
{
    if (m_appId == appId) {
        return;
    }
    m_appId = appId;
    Q_EMIT appIdChanged();
    reload();
}

void SnapshotModel::reload()
{
    QList<Entry> entries;
    if (!m_appId.isEmpty()) {
        for (const QString &base : {Snapshots::root(), Snapshots::warehouseRoot()}) {
            const QDir dir(base + QLatin1Char('/') + m_appId);
            for (const QString &file : Snapshots::archives(dir.path())) {
                Entry entry;
                entry.path = dir.filePath(file);
                entry.fromWarehouse = base == Snapshots::warehouseRoot();
                entry.size = QFileInfo(entry.path).size();

                // File names are <unix time>_<version>.tar.zst
                const QString stem = file.chopped(int(qstrlen(".tar.zst")));
                bool ok = false;
                const qint64 epoch = stem.section(QLatin1Char('_'), 0, 0).toLongLong(&ok);
                entry.date = ok ? QDateTime::fromSecsSinceEpoch(epoch) : QFileInfo(entry.path).birthTime();
                entry.version = stem.section(QLatin1Char('_'), 1);

                QFile info(Snapshots::infoPath(entry.path));
                if (info.open(QIODevice::ReadOnly)) {
                    entry.name = QJsonDocument::fromJson(info.readAll()).object().value(QLatin1String("name")).toString();
                }
                entries << entry;
            }
        }
    }

    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.date > b.date;
    });

    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
    Q_EMIT countChanged();
}

bool SnapshotModel::rename(const QString &archivePath, const QString &name)
{
    if (!Snapshots::writeInfo(archivePath, name)) {
        return false;
    }
    for (qsizetype row = 0; row < m_entries.size(); ++row) {
        if (m_entries.at(row).path == archivePath) {
            m_entries[row].name = name;
            const QModelIndex idx = index(int(row));
            Q_EMIT dataChanged(idx, idx, {NameRole});
        }
    }
    return true;
}

int SnapshotAppsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant SnapshotAppsModel::data(const QModelIndex &index, int role) const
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
    case VersionRole:
        return e.version;
    case InstalledRole:
        return e.installed;
    case HasDataRole:
        return e.hasData;
    case SnapshotCountRole:
        return e.snapshots;
    }
    return {};
}

QHash<int, QByteArray> SnapshotAppsModel::roleNames() const
{
    return {
        {AppIdRole, "appId"},
        {NameRole, "name"},
        {IconRole, "iconSource"},
        {VersionRole, "version"},
        {InstalledRole, "installed"},
        {HasDataRole, "hasData"},
        {SnapshotCountRole, "snapshotCount"},
    };
}

void SnapshotAppsModel::reload(const PackageModel &packages)
{
    const QHash<QString, int> counts = Snapshots::counts();
    QHash<QString, Entry> byId;

    for (const Package &p : packages.packages()) {
        if (p.isRuntime || p.appId == QLatin1String(DEPOT_APP_ID) || byId.contains(p.appId)) {
            continue;
        }
        Entry entry;
        entry.appId = p.appId;
        entry.name = p.name;
        entry.icon = p.icon;
        entry.version = p.version;
        entry.installed = true;
        entry.hasData = p.hasData;
        byId.insert(p.appId, entry);
    }

    // Snapshots of apps that are no longer installed
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        if (!byId.contains(it.key())) {
            Entry entry;
            entry.appId = it.key();
            entry.name = it.key();
            entry.hasData = QFileInfo::exists(Host::userDataRoot() + QLatin1Char('/') + it.key());
            byId.insert(it.key(), entry);
        }
    }

    QList<Entry> entries;
    for (Entry &entry : byId) {
        entry.snapshots = counts.value(entry.appId);
        // Only apps with something to snapshot or restore are worth listing
        if (entry.hasData || entry.snapshots > 0) {
            entries << entry;
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return QString::localeAwareCompare(a.name.toCaseFolded(), b.name.toCaseFolded()) < 0;
    });

    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
    Q_EMIT countChanged();
}

void SnapshotAppsModel::refreshCounts()
{
    const QHash<QString, int> counts = Snapshots::counts();
    for (qsizetype row = 0; row < m_entries.size(); ++row) {
        Entry &entry = m_entries[row];
        const int count = counts.value(entry.appId);
        const bool hasData = QFileInfo::exists(Host::userDataRoot() + QLatin1Char('/') + entry.appId);
        if (entry.snapshots != count || entry.hasData != hasData) {
            entry.snapshots = count;
            entry.hasData = hasData;
            const QModelIndex idx = index(int(row));
            Q_EMIT dataChanged(idx, idx, {SnapshotCountRole, HasDataRole});
        }
    }
}
