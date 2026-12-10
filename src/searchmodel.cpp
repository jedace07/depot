// SPDX-License-Identifier: MPL-2.0

#include "searchmodel.h"

#include "flatpakbackend.h"
#include "host.h"
#include "packagemodel.h"

#include <QtConcurrentRun>

namespace
{
constexpr qsizetype MaxResults = 200;
}

int SearchModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_results.size());
}

QVariant SearchModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    const Result &r = m_results.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return r.name;
    case DescriptionRole:
        return r.description;
    case AppIdRole:
        return r.appId;
    case VersionRole:
        return r.version;
    case BranchRole:
        return r.branch;
    case RemotesRole:
        return r.remotes;
    case InstalledRole:
        return r.installed;
    }
    return {};
}

QHash<int, QByteArray> SearchModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {DescriptionRole, "description"},
        {AppIdRole, "appId"},
        {VersionRole, "version"},
        {BranchRole, "branch"},
        {RemotesRole, "remotes"},
        {InstalledRole, "installed"},
    };
}

void SearchModel::setStatus(Status status, const QString &error)
{
    m_status = status;
    m_error = error;
    Q_EMIT statusChanged();
}

void SearchModel::clear()
{
    ++m_generation;
    beginResetModel();
    m_results.clear();
    endResetModel();
    m_truncated = false;
    setStatus(Idle);
}

void SearchModel::search(const QString &query)
{
    const QString text = query.trimmed();
    clear();
    if (text.isEmpty()) {
        return;
    }
    setStatus(Searching);

    const int generation = m_generation;
    const QString installation = m_installation;
    const QString remote = m_remote;

    QtConcurrent::run([installation, text] {
        return Host::run(Host::flatpak(QStringLiteral("search"), installation) << QStringLiteral("--columns=all") << text);
    }).then(this, [this, generation, remote](const Host::Result &result) {
        if (generation != m_generation) {
            return;
        }
        if (!result.ok()) {
            setStatus(Failed, result.errorText());
            return;
        }

        QList<Result> results;
        const QStringList lines = result.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            // Columns are name, description, id, version, branch, remotes
            const QStringList columns = line.split(QLatin1Char('\t'));
            if (columns.size() < 6) {
                continue;
            }
            Result r;
            r.name = columns.at(0).trimmed();
            r.description = columns.at(1).trimmed();
            r.appId = columns.at(2).trimmed();
            r.version = columns.at(3).trimmed();
            r.branch = columns.at(4).trimmed();
            r.remotes = columns.at(5).trimmed().split(QLatin1Char(','), Qt::SkipEmptyParts);
            if (!remote.isEmpty()) {
                if (!r.remotes.contains(remote)) {
                    continue;
                }
                r.remotes = {remote};
            }
            results << r;
        }

        m_truncated = results.size() > MaxResults;
        if (m_truncated) {
            results.resize(MaxResults);
        }

        beginResetModel();
        m_results = std::move(results);
        endResetModel();
        refreshInstalled();
        setStatus(Done);
    });
}

void SearchModel::refreshInstalled()
{
    const PackageModel *packages = FlatpakBackend::instance()->packageModel();
    for (qsizetype row = 0; row < m_results.size(); ++row) {
        Result &r = m_results[row];
        const bool installed = packages->isInstalled(r.appId, r.branch, m_installation);
        if (r.installed != installed) {
            r.installed = installed;
            const QModelIndex idx = index(int(row));
            Q_EMIT dataChanged(idx, idx, {InstalledRole});
        }
    }
}
