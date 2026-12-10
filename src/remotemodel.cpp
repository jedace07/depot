// SPDX-License-Identifier: MPL-2.0

#include "remotemodel.h"

int RemoteModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_remotes.size());
}

QVariant RemoteModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    const Remote &r = m_remotes.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole:
        return r.title;
    case NameRole:
        return r.name;
    case UrlRole:
        return r.url;
    case InstallationRole:
        return r.installation;
    case CommentRole:
        return r.comment;
    case HomepageRole:
        return r.homepage;
    case PriorityRole:
        return r.priority;
    case DisabledRole:
        return r.disabled;
    case NoEnumerateRole:
        return r.noEnumerate;
    case NoGpgVerifyRole:
        return r.noGpgVerify;
    case PackagesRole:
        return r.packages;
    }
    return {};
}

QHash<int, QByteArray> RemoteModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {TitleRole, "title"},
        {UrlRole, "url"},
        {InstallationRole, "installation"},
        {CommentRole, "comment"},
        {HomepageRole, "homepage"},
        {PriorityRole, "priority"},
        {DisabledRole, "disabled"},
        {NoEnumerateRole, "noEnumerate"},
        {NoGpgVerifyRole, "noGpgVerify"},
        {PackagesRole, "packages"},
    };
}

void RemoteModel::setRemotes(QList<Remote> remotes)
{
    beginResetModel();
    m_remotes = std::move(remotes);
    endResetModel();
    Q_EMIT countChanged();
}

QVariantList RemoteModel::enabledRemotes(const QString &installation) const
{
    QVariantList result;
    for (const Remote &r : m_remotes) {
        if (r.installation == installation && !r.disabled) {
            result << QVariantMap{
                {QStringLiteral("name"), r.name},
                {QStringLiteral("title"), r.title},
            };
        }
    }
    return result;
}

QStringList RemoteModel::names() const
{
    QStringList result;
    for (const Remote &r : m_remotes) {
        if (!result.contains(r.name)) {
            result << r.name;
        }
    }
    result.sort(Qt::CaseInsensitive);
    return result;
}

bool RemoteModel::contains(const QString &installation, const QString &name) const
{
    return std::any_of(m_remotes.cbegin(), m_remotes.cend(), [&](const Remote &r) {
        return r.installation == installation && r.name == name;
    });
}
