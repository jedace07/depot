// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QQmlEngine>
#include <QSortFilterProxyModel>

/// Searches, filters and sorts a PackageModel
class PackageFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filtersChanged)
    Q_PROPERTY(bool showApps MEMBER m_showApps WRITE setShowApps NOTIFY filtersChanged)
    Q_PROPERTY(bool showRuntimes MEMBER m_showRuntimes WRITE setShowRuntimes NOTIFY filtersChanged)
    Q_PROPERTY(QString installation MEMBER m_installation WRITE setInstallation NOTIFY filtersChanged)
    Q_PROPERTY(QString remote MEMBER m_remote WRITE setRemote NOTIFY filtersChanged)
    Q_PROPERTY(QString runtime MEMBER m_runtime WRITE setRuntime NOTIFY filtersChanged)
    Q_PROPERTY(bool eolOnly MEMBER m_eolOnly WRITE setEolOnly NOTIFY filtersChanged)
    Q_PROPERTY(bool maskedOnly MEMBER m_maskedOnly WRITE setMaskedOnly NOTIFY filtersChanged)
    Q_PROPERTY(SortMode sortMode MEMBER m_sortMode WRITE setSortMode NOTIFY filtersChanged)
    Q_PROPERTY(bool filtered READ isFiltered NOTIFY filtersChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum SortMode {
        SortByName,
        SortById,
        SortBySize,
    };
    Q_ENUM(SortMode)

    explicit PackageFilterModel(QObject *parent = nullptr);

    QString searchText() const
    {
        return m_searchText;
    }
    void setSearchText(const QString &text);
    void setShowApps(bool show);
    void setShowRuntimes(bool show);
    void setInstallation(const QString &installation);
    void setRemote(const QString &remote);
    void setRuntime(const QString &runtime);
    void setEolOnly(bool only);
    void setMaskedOnly(bool only);
    void setSortMode(SortMode mode);

    /// Whether anything besides the search text hides packages
    bool isFiltered() const;
    int count() const
    {
        return rowCount();
    }

    Q_INVOKABLE void resetFilters();
    /// The key role of a proxy row, for selection handling
    Q_INVOKABLE QString keyAt(int row) const;
    Q_INVOKABLE QStringList allKeys() const;

Q_SIGNALS:
    void filtersChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    template<typename T>
    void setFilter(T &filter, const T &value);

    QString m_searchText;
    bool m_showApps = true;
    bool m_showRuntimes = true;
    QString m_installation;
    QString m_remote;
    QString m_runtime;
    bool m_eolOnly = false;
    bool m_maskedOnly = false;
    SortMode m_sortMode = SortByName;
};
