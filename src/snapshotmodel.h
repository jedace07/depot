// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QQmlEngine>

class PackageModel;

/// Snapshots are zstd tarballs of an app's ~/.var/app folder, stored as
/// <root>/<app id>/<unix time>_<version>.tar.zst next to a JSON file holding their name.
/// This is the same layout Warehouse uses, so its snapshots are listed too.
namespace Snapshots
{
/// Where Depot writes new snapshots
QString root();
/// Where Warehouse keeps its snapshots, readable since Depot can access ~/.var/app
QString warehouseRoot();
/// The number of snapshots per app id, across both roots
QHash<QString, int> counts();
/// Writes the JSON sidecar of a snapshot archive
bool writeInfo(const QString &archivePath, const QString &name);
}

/// The snapshots of one app
class SnapshotModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString appId READ appId WRITE setAppId NOTIFY appIdChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        DateRole,
        VersionRole,
        SizeRole,
        SizeTextRole,
        FromWarehouseRole,
    };
    Q_ENUM(Roles)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString appId() const
    {
        return m_appId;
    }
    void setAppId(const QString &appId);

    Q_INVOKABLE void reload();
    Q_INVOKABLE bool rename(const QString &archivePath, const QString &name);

Q_SIGNALS:
    void appIdChanged();
    void countChanged();

private:
    struct Entry {
        QString name;
        QString path;
        QDateTime date;
        QString version;
        qint64 size = 0;
        bool fromWarehouse = false;
    };

    QString m_appId;
    QList<Entry> m_entries;
};

/// Every app that has user data or snapshots, for picking which app's snapshots to manage
class SnapshotAppsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Flatpak.snapshotApps")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        AppIdRole = Qt::UserRole + 1,
        NameRole,
        IconRole,
        VersionRole,
        InstalledRole,
        HasDataRole,
        SnapshotCountRole,
    };
    Q_ENUM(Roles)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void reload(const PackageModel &packages);
    /// Recounts snapshots after creating, applying or trashing some
    Q_INVOKABLE void refreshCounts();

Q_SIGNALS:
    void countChanged();

private:
    struct Entry {
        QString appId;
        QString name;
        QString icon;
        QString version;
        bool installed = false;
        bool hasData = false;
        int snapshots = 0;
    };

    QList<Entry> m_entries;
};
