// SPDX-License-Identifier: MPL-2.0

#include "packagefiltermodel.h"

#include "packagemodel.h"

PackageFilterModel::PackageFilterModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
    sort(0);

    connect(this, &QAbstractItemModel::rowsInserted, this, &PackageFilterModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &PackageFilterModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &PackageFilterModel::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &PackageFilterModel::countChanged);
}

template<typename T>
void PackageFilterModel::setFilter(T &filter, const T &value)
{
    if (filter == value) {
        return;
    }
    beginFilterChange();
    filter = value;
    endFilterChange(Direction::Rows);
    Q_EMIT filtersChanged();
}

void PackageFilterModel::setSearchText(const QString &text)
{
    setFilter(m_searchText, text);
}

void PackageFilterModel::setShowApps(bool show)
{
    setFilter(m_showApps, show);
}

void PackageFilterModel::setShowRuntimes(bool show)
{
    setFilter(m_showRuntimes, show);
}

void PackageFilterModel::setInstallation(const QString &installation)
{
    setFilter(m_installation, installation);
}

void PackageFilterModel::setRemote(const QString &remote)
{
    setFilter(m_remote, remote);
}

void PackageFilterModel::setRuntime(const QString &runtime)
{
    setFilter(m_runtime, runtime);
}

void PackageFilterModel::setEolOnly(bool only)
{
    setFilter(m_eolOnly, only);
}

void PackageFilterModel::setMaskedOnly(bool only)
{
    setFilter(m_maskedOnly, only);
}

void PackageFilterModel::setSortMode(SortMode mode)
{
    if (m_sortMode != mode) {
        m_sortMode = mode;
        invalidate();
        Q_EMIT filtersChanged();
    }
}

bool PackageFilterModel::isFiltered() const
{
    return !m_showApps || !m_showRuntimes || !m_installation.isEmpty() || !m_remote.isEmpty() || !m_runtime.isEmpty() || m_eolOnly || m_maskedOnly;
}

void PackageFilterModel::resetFilters()
{
    beginFilterChange();
    m_showApps = true;
    m_showRuntimes = true;
    m_installation.clear();
    m_remote.clear();
    m_runtime.clear();
    m_eolOnly = false;
    m_maskedOnly = false;
    endFilterChange(Direction::Rows);
    Q_EMIT filtersChanged();
}

QString PackageFilterModel::keyAt(int row) const
{
    return index(row, 0).data(PackageModel::KeyRole).toString();
}

QStringList PackageFilterModel::allKeys() const
{
    QStringList keys;
    keys.reserve(rowCount());
    for (int row = 0; row < rowCount(); ++row) {
        keys << keyAt(row);
    }
    return keys;
}

bool PackageFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    const auto value = [&idx](int role) {
        return idx.data(role);
    };

    const bool isRuntime = value(PackageModel::IsRuntimeRole).toBool();
    if ((isRuntime && !m_showRuntimes) || (!isRuntime && !m_showApps)) {
        return false;
    }
    if (!m_installation.isEmpty() && value(PackageModel::InstallationRole).toString() != m_installation) {
        return false;
    }
    if (!m_remote.isEmpty() && value(PackageModel::OriginRole).toString() != m_remote) {
        return false;
    }
    if (!m_runtime.isEmpty() && value(PackageModel::RuntimeRole).toString() != m_runtime) {
        return false;
    }
    if (m_eolOnly && !value(PackageModel::IsEolRole).toBool()) {
        return false;
    }
    if (m_maskedOnly && !value(PackageModel::IsMaskedRole).toBool() && !value(PackageModel::IsPinnedRole).toBool()) {
        return false;
    }

    const QString search = m_searchText.trimmed();
    if (search.isEmpty()) {
        return true;
    }
    for (const int role : {PackageModel::NameRole, PackageModel::AppIdRole, PackageModel::RefRole, PackageModel::OriginRole}) {
        if (value(role).toString().contains(search, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

bool PackageFilterModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    // Apps come before runtimes so the list can show them as two sections, except when sorting by
    // size, where the biggest packages of either kind should come first
    if (m_sortMode != SortBySize) {
        const bool leftRuntime = left.data(PackageModel::IsRuntimeRole).toBool();
        if (leftRuntime != right.data(PackageModel::IsRuntimeRole).toBool()) {
            return !leftRuntime;
        }
    } else {
        const auto l = left.data(PackageModel::SizeRole).toLongLong();
        const auto r = right.data(PackageModel::SizeRole).toLongLong();
        if (l != r) {
            return l > r;
        }
    }

    const int primary = m_sortMode == SortById ? PackageModel::AppIdRole : PackageModel::NameRole;
    const int order = QString::localeAwareCompare(left.data(primary).toString().toCaseFolded(), right.data(primary).toString().toCaseFolded());
    if (order != 0) {
        return order < 0;
    }
    return left.data(PackageModel::RefRole).toString() < right.data(PackageModel::RefRole).toString();
}
