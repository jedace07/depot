// SPDX-License-Identifier: MPL-2.0

#include "packagemodel.h"

int PackageModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_packages.size());
}

QVariant PackageModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    const Package &p = m_packages.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return p.name;
    case AppIdRole:
        return p.appId;
    case VersionRole:
        return p.version;
    case BranchRole:
        return p.branch;
    case ArchRole:
        return p.arch;
    case OriginRole:
        return p.origin;
    case InstallationRole:
        return p.installation;
    case RefRole:
        return p.ref;
    case FullRefRole:
        return p.fullRef();
    case KeyRole:
        return p.key();
    case SizeRole:
        return p.size;
    case SizeTextRole:
        return p.sizeText;
    case RuntimeRole:
        return p.runtime;
    case IconRole:
        return p.icon;
    case IsRuntimeRole:
        return p.isRuntime;
    case IsEolRole:
        return p.isEol;
    case EolReasonRole:
        return p.eolReason;
    case EolRebaseRole:
        return p.eolRebase;
    case IsMaskedRole:
        return p.isMasked;
    case IsPinnedRole:
        return p.isPinned;
    case HasDataRole:
        return p.hasData;
    case DataPathRole:
        return p.dataPath();
    case DependentsRole:
        return p.dependents;
    }
    return {};
}

QHash<int, QByteArray> PackageModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {AppIdRole, "appId"},
        {VersionRole, "version"},
        {BranchRole, "branch"},
        {ArchRole, "arch"},
        {OriginRole, "origin"},
        {InstallationRole, "installation"},
        {RefRole, "ref"},
        {FullRefRole, "fullRef"},
        {KeyRole, "key"},
        {SizeRole, "size"},
        {SizeTextRole, "sizeText"},
        {RuntimeRole, "runtime"},
        {IconRole, "iconSource"},
        {IsRuntimeRole, "isRuntime"},
        {IsEolRole, "isEol"},
        {EolReasonRole, "eolReason"},
        {EolRebaseRole, "eolRebase"},
        {IsMaskedRole, "isMasked"},
        {IsPinnedRole, "isPinned"},
        {HasDataRole, "hasData"},
        {DataPathRole, "dataPath"},
        {DependentsRole, "dependents"},
    };
}

void PackageModel::setPackages(QList<Package> packages)
{
    beginResetModel();
    m_packages = std::move(packages);
    m_index.clear();
    for (qsizetype i = 0; i < m_packages.size(); ++i) {
        m_index.insert(m_packages.at(i).key(), i);
    }
    endResetModel();
    Q_EMIT countChanged();
}

const Package *PackageModel::find(const QString &key) const
{
    const auto it = m_index.constFind(key);
    return it == m_index.cend() ? nullptr : &m_packages.at(*it);
}

const Package *PackageModel::findRef(const QString &ref, const QString &installation) const
{
    const QString bare = ref.section(QLatin1Char('/'), -3);
    const Package *fallback = nullptr;
    for (const Package &p : m_packages) {
        if (p.ref != bare) {
            continue;
        }
        if (installation.isEmpty() || p.installation == installation) {
            return &p;
        }
        if (!fallback) {
            fallback = &p;
        }
    }
    return fallback;
}

int PackageModel::appCount() const
{
    return int(std::count_if(m_packages.cbegin(), m_packages.cend(), [](const Package &p) {
        return !p.isRuntime;
    }));
}

QStringList PackageModel::installationsInUse() const
{
    QStringList result;
    for (const Package &p : m_packages) {
        if (!result.contains(p.installation)) {
            result << p.installation;
        }
    }
    return result;
}

int PackageModel::runtimeCount() const
{
    return int(m_packages.size()) - appCount();
}

QVariantMap PackageModel::toMap(const Package &package) const
{
    QVariantMap map;
    const auto row = m_index.value(package.key(), -1);
    if (row < 0) {
        return map;
    }
    const QModelIndex idx = index(int(row));
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
        map.insert(QString::fromLatin1(it.value()), data(idx, it.key()));
    }
    return map;
}

QVariantMap PackageModel::get(const QString &key) const
{
    const Package *p = find(key);
    return p ? toMap(*p) : QVariantMap();
}

QVariantMap PackageModel::getRef(const QString &ref, const QString &installation) const
{
    const Package *p = findRef(ref, installation);
    return p ? toMap(*p) : QVariantMap();
}

QVariantList PackageModel::dependentsOf(const QString &runtimeRef) const
{
    const QString bare = runtimeRef.section(QLatin1Char('/'), -3);
    QVariantList result;
    for (const Package &p : m_packages) {
        if (!p.isRuntime && p.runtime == bare) {
            result << toMap(p);
        }
    }
    return result;
}

bool PackageModel::isInstalled(const QString &appId, const QString &branch, const QString &installation) const
{
    return std::any_of(m_packages.cbegin(), m_packages.cend(), [&](const Package &p) {
        return p.appId == appId && (branch.isEmpty() || p.branch == branch) && (installation.isEmpty() || p.installation == installation);
    });
}
