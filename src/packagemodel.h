// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "package.h"

#include <QAbstractListModel>
#include <QQmlEngine>

/// Every installed app and runtime across all installations
class PackageModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Flatpak.packages")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int appCount READ appCount NOTIFY countChanged)
    Q_PROPERTY(int runtimeCount READ runtimeCount NOTIFY countChanged)
    /// The installations that hold at least one package, so the UI only names installations when it matters
    Q_PROPERTY(QStringList installationsInUse READ installationsInUse NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        AppIdRole,
        VersionRole,
        BranchRole,
        ArchRole,
        OriginRole,
        InstallationRole,
        RefRole,
        FullRefRole,
        KeyRole,
        SizeRole,
        SizeTextRole,
        RuntimeRole,
        IconRole,
        IsRuntimeRole,
        IsEolRole,
        EolReasonRole,
        EolRebaseRole,
        IsMaskedRole,
        IsPinnedRole,
        HasDataRole,
        DataPathRole,
        DependentsRole,
    };
    Q_ENUM(Roles)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setPackages(QList<Package> packages);
    const QList<Package> &packages() const
    {
        return m_packages;
    }
    const Package *find(const QString &key) const;
    /// Finds a package by ref (id/arch/branch, or with a kind prefix), preferring the given installation
    const Package *findRef(const QString &ref, const QString &installation = {}) const;

    int appCount() const;
    QStringList installationsInUse() const;
    int runtimeCount() const;

    /// Every role of the package with this key, or an empty map when it is no longer installed
    Q_INVOKABLE QVariantMap get(const QString &key) const;
    /// Every role of the runtime with this ref, preferring the given installation
    Q_INVOKABLE QVariantMap getRef(const QString &ref, const QString &installation = {}) const;
    /// The apps that use the runtime with this ref
    Q_INVOKABLE QVariantList dependentsOf(const QString &runtimeRef) const;
    Q_INVOKABLE bool isInstalled(const QString &appId, const QString &branch = {}, const QString &installation = {}) const;

Q_SIGNALS:
    void countChanged();

private:
    QVariantMap toMap(const Package &package) const;

    QList<Package> m_packages;
    QHash<QString, qsizetype> m_index;
};
