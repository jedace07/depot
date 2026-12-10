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

void PackageFilterModel::changed()
{
    beginFilterChange();
    endFilterChange(Direction::Rows);
    Q_EMIT filtersChanged();
}

void PackageFilterModel::setSearchText(const QString &text)
{
    if (m_searchText != text) {
        m_searchText = text;
        changed();
    }
}

void PackageFilterModel::setShowApps(bool show)
{
    if (m_showApps != show) {
        m_showApps = show;
        changed();
    }
}

void PackageFilterModel::setShowRuntimes(bool show)
{
    if (m_showRuntimes != show) {
        m_showRuntimes = show;
        changed();
    }
}

void PackageFilterModel::setInstallation(const QString &installation)
{
    if (m_installation != installation) {
        m_installation = installation;
        changed();
    }
}

void PackageFilterModel::setRemote(const QString &remote)
{
    if (m_remote != remote) {
        m_remote = remote;
        changed();
    }
}

void PackageFilterModel::setRuntime(const QString &runtime)
{
    if (m_runtime != runtime) {
        m_runtime = runtime;
        changed();
    }
}

void PackageFilterModel::setEolOnly(bool only)
{
    if (m_eolOnly != only) {
        m_eolOnly = only;
        changed();
    }
}

void PackageFilterModel::setMaskedOnly(bool only)
{
    if (m_maskedOnly != only) {
        m_maskedOnly = only;
        changed();
    }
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
    m_showApps = true;
    m_showRuntimes = true;
    m_installation.clear();
    m_remote.clear();
    m_runtime.clear();
    m_eolOnly = false;
    m_maskedOnly = false;
    changed();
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
