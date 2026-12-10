// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QThreadPool>

class PackageModel;

/// The per app data folders in ~/.var/app, both for installed apps and leftovers
class UserDataModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Flatpak.userData")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(qint64 activeSize READ activeSize NOTIFY sizesChanged)
    Q_PROPERTY(qint64 leftoverSize READ leftoverSize NOTIFY sizesChanged)
    Q_PROPERTY(int activeCount READ activeCount NOTIFY countChanged)
    Q_PROPERTY(int leftoverCount READ leftoverCount NOTIFY countChanged)
    Q_PROPERTY(bool calculating READ calculating NOTIFY sizesChanged)

public:
    enum Roles {
        AppIdRole = Qt::UserRole + 1,
        NameRole,
        IconRole,
        PathRole,
        SizeRole,
        SizeTextRole,
        InstalledRole,
        InstallationsRole,
    };
    Q_ENUM(Roles)

    explicit UserDataModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// Rescans ~/.var/app, matching folders with the installed packages
    void reload(const PackageModel &packages);

    qint64 activeSize() const;
    qint64 leftoverSize() const;
    int activeCount() const;
    int leftoverCount() const;
    bool calculating() const
    {
        return m_pending > 0;
    }

    Q_INVOKABLE qint64 sizeOf(const QStringList &paths) const;
    Q_INVOKABLE QString formatSize(qint64 bytes) const;

Q_SIGNALS:
    void countChanged();
    void sizesChanged();

private:
    struct Entry {
        QString appId;
        QString name;
        QString icon;
        QString path;
        qint64 size = -1;
        QStringList installations;
    };

    qint64 total(bool installed) const;

    QList<Entry> m_entries;
    QThreadPool m_pool;
    int m_generation = 0;
    int m_pending = 0;
};
