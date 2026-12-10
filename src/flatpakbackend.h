// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "package.h"
#include "packagemodel.h"
#include "remotemodel.h"
#include "snapshotmodel.h"
#include "userdatamodel.h"

#include <QFileSystemWatcher>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>

/// Reads the state of every Flatpak installation and queues changes to it
class FlatpakBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Flatpak)
    QML_SINGLETON
    Q_PROPERTY(PackageModel *packages READ packageModel CONSTANT)
    Q_PROPERTY(RemoteModel *remotes READ remoteModel CONSTANT)
    Q_PROPERTY(UserDataModel *userData READ userDataModel CONSTANT)
    Q_PROPERTY(SnapshotAppsModel *snapshotApps READ snapshotAppsModel CONSTANT)
    Q_PROPERTY(QVariantList installations READ installations NOTIFY installationsChanged)
    Q_PROPERTY(QStringList usedRuntimes READ usedRuntimes NOTIFY loaded)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool everLoaded READ everLoaded NOTIFY loadingChanged)
    Q_PROPERTY(QString loadError READ loadError NOTIFY loadingChanged)
    Q_PROPERTY(bool sandboxed READ sandboxed CONSTANT)
    Q_PROPERTY(QString snapshotsFolder READ snapshotsFolder CONSTANT)
    Q_PROPERTY(QList<QUrl> pendingFiles READ pendingFiles NOTIFY pendingFilesChanged)

public:
    static FlatpakBackend *instance();
    static FlatpakBackend *create(QQmlEngine *engine, QJSEngine *);

    PackageModel *packageModel() const
    {
        return m_packages;
    }
    RemoteModel *remoteModel() const
    {
        return m_remotes;
    }
    UserDataModel *userDataModel() const
    {
        return m_userData;
    }
    SnapshotAppsModel *snapshotAppsModel() const
    {
        return m_snapshotApps;
    }
    QVariantList installations() const;
    QStringList usedRuntimes() const;
    bool loading() const
    {
        return m_loading;
    }
    bool everLoaded() const
    {
        return m_everLoaded;
    }
    QString loadError() const
    {
        return m_loadError;
    }
    bool sandboxed() const;
    QString snapshotsFolder() const;
    QList<QUrl> pendingFiles() const
    {
        return m_pendingFiles;
    }

    /// Files passed on the command line, which the UI offers to install
    void addPendingFiles(const QList<QUrl> &files);
    Q_INVOKABLE void clearPendingFiles();

    /// Reloads every installation; `remeasure` also measures all user data again, for a manual refresh
    Q_INVOKABLE void reload(bool remeasure = false);

    // Queries, answering through a JavaScript callback
    /// Calls back with the `flatpak info` fields of a package, keyed in lowercase
    Q_INVOKABLE void fetchInfo(const QString &key, const QJSValue &callback);
    /// Calls back with the commit history of a package's ref on its remote
    Q_INVOKABLE void fetchCommits(const QString &key, const QJSValue &callback);

    // Package actions
    Q_INVOKABLE bool run(const QString &key);
    Q_INVOKABLE void uninstall(const QStringList &keys, bool trashData);
    Q_INVOKABLE void uninstallUnused();
    Q_INVOKABLE void setMasked(const QString &key, bool masked);
    Q_INVOKABLE void setPinned(const QString &key, bool pinned);
    Q_INVOKABLE void changeVersion(const QString &key, const QString &commit, bool mask);
    Q_INVOKABLE void install(const QString &installation, const QString &remote, const QStringList &refs);
    Q_INVOKABLE void installFile(const QUrl &file, const QString &installation);
    Q_INVOKABLE QString launchCommand(const QString &key) const;

    // Remote actions
    Q_INVOKABLE void addRemote(const QString &installation, const QString &name, const QString &title, const QString &location);
    Q_INVOKABLE void removeRemote(const QString &installation, const QString &name);
    Q_INVOKABLE void setRemoteEnabled(const QString &installation, const QString &name, bool enabled);
    /// Well known remotes for the add remote dialog
    Q_INVOKABLE QVariantList popularRemotes() const;

    // User data and snapshots
    Q_INVOKABLE void trashUserData(const QStringList &paths);
    Q_INVOKABLE void createSnapshots(const QStringList &appIds, const QString &name);
    Q_INVOKABLE void applySnapshot(const QString &appId, const QString &archive);
    Q_INVOKABLE void trashSnapshots(const QStringList &archives);

    // Helpers
    Q_INVOKABLE QString installationName(const QString &installation) const;
    Q_INVOKABLE QString formatSize(qint64 bytes) const;
    Q_INVOKABLE QString fileKind(const QUrl &file) const;
    Q_INVOKABLE QString fileName(const QUrl &file) const;
    Q_INVOKABLE void openFolder(const QString &path) const;
    Q_INVOKABLE void openUrl(const QUrl &url) const;
    Q_INVOKABLE void copyToClipboard(const QString &text) const;
    Q_INVOKABLE bool exists(const QString &path) const;
    Q_INVOKABLE QString dataPathFor(const QString &appId) const;

Q_SIGNALS:
    void loadingChanged();
    void loaded();
    void installationsChanged();
    void pendingFilesChanged();
    /// Snapshots were created, applied or trashed
    void snapshotsChanged();

private:
    explicit FlatpakBackend(QObject *parent = nullptr);

    struct LoadResult {
        QList<Installation> installations;
        QList<Package> packages;
        QList<Remote> remotes;
        QString error;
    };
    static LoadResult load();
    void applyLoad(LoadResult result);
    void watchInstallations();
    void callBack(const QJSValue &callback, const QVariant &value);

    PackageModel *m_packages;
    RemoteModel *m_remotes;
    UserDataModel *m_userData;
    SnapshotAppsModel *m_snapshotApps;
    QList<Installation> m_installations;
    QFileSystemWatcher m_watcher;
    QTimer m_changeTimer;
    QJSEngine *m_engine = nullptr;
    QList<QUrl> m_pendingFiles;
    bool m_loading = false;
    bool m_reloadQueued = false;
    bool m_remeasure = false;
    bool m_everLoaded = false;
    QString m_loadError;
};
