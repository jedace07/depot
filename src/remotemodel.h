// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "package.h"

#include <QAbstractListModel>
#include <QQmlEngine>

/// The remotes of every installation
class RemoteModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Flatpak.remotes")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        TitleRole,
        UrlRole,
        InstallationRole,
        CommentRole,
        HomepageRole,
        PriorityRole,
        DisabledRole,
        NoEnumerateRole,
        NoGpgVerifyRole,
        PackagesRole,
    };
    Q_ENUM(Roles)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setRemotes(QList<Remote> remotes);
    const QList<Remote> &remotes() const
    {
        return m_remotes;
    }

    /// The enabled remotes of an installation, as maps with name and title keys
    Q_INVOKABLE QVariantList enabledRemotes(const QString &installation) const;
    /// Distinct names of every remote, across installations
    Q_INVOKABLE QStringList names() const;
    Q_INVOKABLE bool contains(const QString &installation, const QString &name) const;

Q_SIGNALS:
    void countChanged();

private:
    QList<Remote> m_remotes;
};
