// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>

/// Results of `flatpak search` for one installation, optionally limited to one remote
class SearchModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString installation MEMBER m_installation NOTIFY installationChanged)
    Q_PROPERTY(QString remote MEMBER m_remote NOTIFY remoteChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY statusChanged)
    Q_PROPERTY(bool truncated READ truncated NOTIFY statusChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY statusChanged)

public:
    enum Status {
        Idle,
        Searching,
        Done,
        Failed,
    };
    Q_ENUM(Status)

    enum Roles {
        NameRole = Qt::UserRole + 1,
        DescriptionRole,
        AppIdRole,
        VersionRole,
        BranchRole,
        RemotesRole,
        InstalledRole,
    };
    Q_ENUM(Roles)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Status status() const
    {
        return m_status;
    }
    QString errorString() const
    {
        return m_error;
    }
    bool truncated() const
    {
        return m_truncated;
    }

    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void clear();
    /// Updates which results are already installed
    Q_INVOKABLE void refreshInstalled();

Q_SIGNALS:
    void installationChanged();
    void remoteChanged();
    void statusChanged();

private:
    struct Result {
        QString name;
        QString description;
        QString appId;
        QString version;
        QString branch;
        QStringList remotes;
        bool installed = false;
    };

    void setStatus(Status status, const QString &error = {});

    QString m_installation = QStringLiteral("system");
    QString m_remote;
    Status m_status = Idle;
    QString m_error;
    bool m_truncated = false;
    int m_generation = 0;
    QList<Result> m_results;
};
