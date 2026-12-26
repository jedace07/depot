// SPDX-License-Identifier: MPL-2.0

#include "flatpakbackend.h"

#include "host.h"
#include "packagemodel.h"
#include "remotemodel.h"
#include "snapshotmodel.h"
#include "snapshots.h"
#include "taskqueue.h"
#include "userdatamodel.h"

#include <KLocalizedString>

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrentRun>

namespace
{
/// A step running a flatpak command that asks for confirmation, such as install or uninstall, which
/// goes ahead without asking. The usual way, -y, also stops flatpak from asking polkit for a password,
/// so outside the user installation any change that needs one would be refused, as installing a
/// bundle always does. There the task queue answers the questions instead
TaskStep confirmedStep(const QString &subcommand, const QString &installation)
{
    TaskStep step;
    step.command = Host::flatpak(subcommand, installation);
    if (installation == QLatin1String("user")) {
        step.command << QStringLiteral("-y");
    } else {
        step.answerPrompts = true;
    }
    step.progress = TaskStep::Progress::Flatpak;
    return step;
}

/// A step running any other flatpak command, which never asks anything
TaskStep plainStep(const QString &subcommand, const QString &installation, const QStringList &arguments)
{
    return {.command = Host::flatpak(subcommand, installation) << arguments};
}

TaskStep maskStep(const Package &package, bool masked)
{
    return plainStep(QStringLiteral("mask"), package.installation, masked ? QStringList{package.appId} : QStringList{QStringLiteral("--remove"), package.appId});
}

TaskStep trashStep(const QStringList &paths)
{
    return {
        .label = i18nc("@info:status", "Moving user data to the trash"),
        .work =
            [paths] {
                return Host::trash(paths);
            },
    };
}

}

FlatpakBackend::FlatpakBackend(QObject *parent)
    : QObject(parent)
    , m_packages(new PackageModel(this))
    , m_remotes(new RemoteModel(this))
    , m_userData(new UserDataModel(this))
    , m_snapshotApps(new SnapshotAppsModel(this))
{
    // Flatpak touches .changed in an installation whenever it changes, including from other apps
    m_changeTimer.setSingleShot(true);
    m_changeTimer.setInterval(1500);
    connect(&m_changeTimer, &QTimer::timeout, this, [this] {
        // Tasks change installations too, so wait until they are over. Most reload by themselves then
        if (TaskQueue::instance()->busy()) {
            m_changeTimer.start();
            return;
        }
        reload();
    });
    const auto onChanged = [this] {
        watchInstallations();
        m_changeTimer.start();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, onChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, onChanged);

    connect(TaskQueue::instance(), &TaskQueue::reloadNeeded, this, [this] {
        reload();
    });

    reload();
}

FlatpakBackend *FlatpakBackend::instance()
{
    static FlatpakBackend *backend = new FlatpakBackend(qApp);
    return backend;
}

FlatpakBackend *FlatpakBackend::create(QQmlEngine *engine, QJSEngine *)
{
    auto *backend = instance();
    backend->m_engine = engine;
    QJSEngine::setObjectOwnership(backend, QJSEngine::CppOwnership);
    return backend;
}

QVariantList FlatpakBackend::installations() const
{
    QVariantList result;
    for (const Installation &installation : m_installations) {
        result << QVariantMap{
            {QStringLiteral("id"), installation.id},
            {QStringLiteral("name"), installation.displayName},
        };
    }
    return result;
}

QStringList FlatpakBackend::usedRuntimes() const
{
    QStringList result;
    for (const Package &p : m_packages->packages()) {
        if (!p.isRuntime && !p.runtime.isEmpty() && !result.contains(p.runtime)) {
            result << p.runtime;
        }
    }
    result.sort(Qt::CaseInsensitive);
    return result;
}

QString FlatpakBackend::snapshotsFolder() const
{
    return Snapshots::root();
}

void FlatpakBackend::reload(bool remeasure)
{
    m_remeasure = m_remeasure || remeasure;
    if (m_loading) {
        m_reloadQueued = true;
        return;
    }
    m_changeTimer.stop();
    m_loading = true;
    Q_EMIT loadingChanged();

    QtConcurrent::run(&FlatpakState::load).then(this, [this](FlatpakState state) {
        apply(std::move(state));
    });
}

void FlatpakBackend::apply(FlatpakState state)
{
    m_loadError = state.error;
    if (state.error.isEmpty()) {
        m_installations = std::move(state.installations);
        Q_EMIT installationsChanged();
        m_packages->setPackages(std::move(state.packages));
        m_remotes->setRemotes(std::move(state.remotes));
        m_userData->reload(*m_packages, m_remeasure);
        m_remeasure = false;
        m_snapshotApps->reload(*m_packages);
        watchInstallations();
        m_everLoaded = true;
        Q_EMIT loaded();
    }

    m_loading = false;
    Q_EMIT loadingChanged();

    if (m_reloadQueued) {
        m_reloadQueued = false;
        reload();
    }
}

void FlatpakBackend::watchInstallations()
{
    QStringList paths;
    for (const Installation &installation : std::as_const(m_installations)) {
        if (installation.path.isEmpty() || !QFileInfo::exists(installation.path)) {
            continue;
        }
        paths << installation.path;
        const QString changed = installation.path + QStringLiteral("/.changed");
        if (QFileInfo::exists(changed)) {
            paths << changed;
        }
    }
    paths << Host::userDataRoot();

    const QStringList watched = m_watcher.files() + m_watcher.directories();
    for (const QString &path : std::as_const(paths)) {
        if (!watched.contains(path)) {
            m_watcher.addPath(path);
        }
    }
}

void FlatpakBackend::callBack(const QJSValue &callback, const QVariant &value)
{
    if (!callback.isCallable() || !m_engine) {
        return;
    }
    QJSValue function = callback;
    function.call({m_engine->toScriptValue(value)});
}

void FlatpakBackend::fetchInfo(const QString &key, const QJSValue &callback)
{
    const Package *package = m_packages->find(key);
    if (!package) {
        return;
    }

    const QStringList command = Host::flatpak(QStringLiteral("info"), package->installation) << package->fullRef();
    QtConcurrent::run([command] {
        return Host::run(command, {{QStringLiteral("LC_ALL"), QStringLiteral("C")}});
    }).then(this, [this, callback](const Host::Result &result) {
        QVariantMap info;
        if (!result.ok()) {
            info.insert(QStringLiteral("error"), result.errorText());
            callBack(callback, info);
            return;
        }

        QStringList output = Host::lines(result.out);
        // The first line reads "Name - Summary"
        if (!output.isEmpty() && !output.first().contains(QLatin1String(": "))) {
            const QString first = output.takeFirst();
            const qsizetype separator = first.indexOf(QLatin1String(" - "));
            if (separator >= 0) {
                info.insert(QStringLiteral("summary"), first.mid(separator + 3).trimmed());
            }
        }
        for (const QString &line : std::as_const(output)) {
            const qsizetype separator = line.indexOf(QLatin1String(": "));
            if (separator < 0) {
                continue;
            }
            info.insert(line.left(separator).trimmed().toLower(), line.mid(separator + 2).trimmed());
        }
        callBack(callback, info);
    });
}

void FlatpakBackend::fetchCommits(const QString &key, const QJSValue &callback)
{
    const Package *package = m_packages->find(key);
    if (!package) {
        return;
    }

    const QStringList command = Host::flatpak(QStringLiteral("remote-info"), package->installation)
        << QStringLiteral("--log") << package->origin << package->fullRef();
    QtConcurrent::run([command] {
        return Host::run(command, {{QStringLiteral("LC_ALL"), QStringLiteral("C")}});
    }).then(this, [this, callback](const Host::Result &result) {
        QVariantMap reply;
        if (!result.ok()) {
            reply.insert(QStringLiteral("error"), result.errorText());
            callBack(callback, reply);
            return;
        }

        QVariantList commits;
        QVariantMap current;
        for (const QString &line : Host::lines(result.out)) {
            const qsizetype separator = line.indexOf(QLatin1String(": "));
            if (separator < 0) {
                continue;
            }
            const QString field = line.left(separator).trimmed();
            const QString value = line.mid(separator + 2).trimmed();
            if (field == QLatin1String("Commit")) {
                if (!current.isEmpty()) {
                    commits << current;
                }
                current = {{QStringLiteral("commit"), value}};
            } else if (!current.isEmpty() && field == QLatin1String("Subject")) {
                current.insert(QStringLiteral("subject"), value);
            } else if (!current.isEmpty() && field == QLatin1String("Date")) {
                current.insert(QStringLiteral("date"), value);
            }
        }
        if (!current.isEmpty()) {
            commits << current;
        }
        reply.insert(QStringLiteral("commits"), commits);
        callBack(callback, reply);
    });
}

bool FlatpakBackend::run(const QString &key)
{
    const Package *package = m_packages->find(key);
    if (!package || package->isRuntime) {
        return false;
    }
    return Host::startDetached(Host::flatpak(QStringLiteral("run"), package->installation)
                               << QStringLiteral("--branch=") + package->branch << QStringLiteral("--arch=") + package->arch << package->appId);
}

QString FlatpakBackend::launchCommand(const QString &key) const
{
    const Package *package = m_packages->find(key);
    if (!package) {
        return {};
    }
    QString command = QStringLiteral("flatpak run");
    if (package->installation != QLatin1String("system")) {
        command += QLatin1Char(' ') + Host::installationFlag(package->installation);
    }
    if (package->branch != QLatin1String("stable")) {
        command += QStringLiteral(" --branch=") + package->branch;
    }
    return command + QLatin1Char(' ') + package->appId;
}

void FlatpakBackend::uninstall(const QStringList &keys, bool trashData)
{
    QMap<QString, QStringList> refsByInstallation;
    QSet<QString> removedKeys;
    QStringList names;
    QStringList appIds;
    for (const QString &key : keys) {
        const Package *package = m_packages->find(key);
        if (!package) {
            continue;
        }
        refsByInstallation[package->installation] << package->fullRef();
        removedKeys.insert(key);
        names << package->name;
        if (!package->isRuntime && !appIds.contains(package->appId)) {
            appIds << package->appId;
        }
    }
    if (refsByInstallation.isEmpty()) {
        return;
    }

    Task task;
    task.title = names.size() == 1 ? i18nc("@info:status", "Uninstalling %1", names.first()) : i18ncp("@info:status", "Uninstalling %1 package", "Uninstalling %1 packages", names.size());
    task.doneMessage = names.size() == 1 ? i18nc("@info", "Uninstalled %1", names.first()) : i18ncp("@info", "Uninstalled %1 package", "Uninstalled %1 packages", names.size());

    for (auto it = refsByInstallation.cbegin(); it != refsByInstallation.cend(); ++it) {
        TaskStep step = confirmedStep(QStringLiteral("uninstall"), it.key());
        step.label = i18nc("@info:status", "Uninstalling from %1", installationName(it.key()));
        step.command << it.value();
        task.steps << step;
    }

    if (trashData) {
        // Data is shared by every installed copy of an app, so it stays while another copy remains
        QStringList paths;
        for (const QString &appId : std::as_const(appIds)) {
            const bool remains = std::any_of(m_packages->packages().cbegin(), m_packages->packages().cend(), [&](const Package &p) {
                return p.appId == appId && !removedKeys.contains(p.key());
            });
            if (!remains) {
                paths << Host::userDataPath(appId);
            }
        }
        if (!paths.isEmpty()) {
            task.steps << trashStep(paths);
        }
    }

    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::uninstallUnused()
{
    Task task;
    task.title = i18nc("@info:status", "Removing unused runtimes");
    task.doneMessage = i18nc("@info", "Removed unused runtimes");
    for (const Installation &installation : std::as_const(m_installations)) {
        const bool hasRuntimes = std::any_of(m_packages->packages().cbegin(), m_packages->packages().cend(), [&](const Package &p) {
            return p.isRuntime && p.installation == installation.id;
        });
        if (!hasRuntimes) {
            continue;
        }
        TaskStep step = confirmedStep(QStringLiteral("uninstall"), installation.id);
        step.label = i18nc("@info:status", "Removing unused runtimes from %1", installation.displayName);
        step.command << QStringLiteral("--unused");
        task.steps << step;
    }
    if (!task.steps.isEmpty()) {
        TaskQueue::instance()->enqueue(std::move(task));
    }
}

void FlatpakBackend::setMasked(const QString &key, bool masked)
{
    const Package *package = m_packages->find(key);
    if (!package) {
        return;
    }
    TaskQueue::instance()->enqueue({
        .title = masked ? i18nc("@info:status", "Disabling updates for %1", package->name) : i18nc("@info:status", "Enabling updates for %1", package->name),
        .doneMessage = masked ? i18nc("@info", "Updates disabled for %1", package->name) : i18nc("@info", "Updates enabled for %1", package->name),
        .steps = {maskStep(*package, masked)},
    });
}

void FlatpakBackend::setPinned(const QString &key, bool pinned)
{
    const Package *package = m_packages->find(key);
    if (!package || !package->isRuntime) {
        return;
    }
    const QString ref = package->fullRef();
    TaskQueue::instance()->enqueue({
        .title = pinned ? i18nc("@info:status", "Pinning %1", package->name) : i18nc("@info:status", "Unpinning %1", package->name),
        .doneMessage = pinned ? i18nc("@info", "Pinned %1", package->name) : i18nc("@info", "Unpinned %1", package->name),
        .steps = {plainStep(QStringLiteral("pin"), package->installation, pinned ? QStringList{ref} : QStringList{QStringLiteral("--remove"), ref})},
    });
}

void FlatpakBackend::changeVersion(const QString &key, const QString &commit, bool mask)
{
    const Package *package = m_packages->find(key);
    if (!package) {
        return;
    }

    Task task;
    task.title = i18nc("@info:status", "Changing the version of %1", package->name);
    task.doneMessage = i18nc("@info", "Changed the version of %1", package->name);

    // Masked refs are skipped by updates, so the mask is lifted for the switch, and put back even if
    // the switch fails
    if (package->isMasked) {
        task.steps << maskStep(*package, false);
        task.cleanup = [command = maskStep(*package, true).command] {
            Host::run(command);
        };
    }

    TaskStep update = confirmedStep(QStringLiteral("update"), package->installation);
    update.label = i18nc("@info:status", "Downloading");
    update.command << QStringLiteral("--commit=") + commit << package->fullRef();
    task.steps << update;

    if (mask || package->isMasked) {
        task.steps << maskStep(*package, true);
    }

    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::install(const QString &installation, const QString &remote, const QStringList &refs)
{
    if (refs.isEmpty()) {
        return;
    }
    Task task;
    task.title = refs.size() == 1 ? i18nc("@info:status", "Installing %1", refs.first().section(QStringLiteral("//"), 0, 0))
                                  : i18ncp("@info:status", "Installing %1 package", "Installing %1 packages", refs.size());
    task.doneMessage = refs.size() == 1 ? i18nc("@info", "Installed %1", refs.first().section(QStringLiteral("//"), 0, 0))
                                        : i18ncp("@info", "Installed %1 package", "Installed %1 packages", refs.size());
    TaskStep step = confirmedStep(QStringLiteral("install"), installation);
    step.label = i18nc("@info:status", "Installing");
    step.command << remote << refs;
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

FlatpakBackend::FileKind FlatpakBackend::fileKind(const QUrl &file) const
{
    const QString name = file.fileName().toLower();
    if (name.endsWith(QLatin1String(".flatpakref"))) {
        return RefFile;
    }
    if (name.endsWith(QLatin1String(".flatpakrepo"))) {
        return RepoFile;
    }
    if (name.endsWith(QLatin1String(".flatpak"))) {
        return BundleFile;
    }
    return UnknownFile;
}

QString FlatpakBackend::fileName(const QUrl &file) const
{
    return file.fileName();
}

QString FlatpakBackend::remoteNameFor(const QUrl &file) const
{
    static const QRegularExpression suffix(QStringLiteral(R"(\.flatpakrepo$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression invalid(QStringLiteral("[^A-Za-z0-9._-]"));
    static const QRegularExpression invalidStart(QStringLiteral("^[^A-Za-z0-9]+"));
    return file.fileName().remove(suffix).replace(invalid, QStringLiteral("-")).remove(invalidStart);
}

void FlatpakBackend::installFile(const QUrl &file, const QString &installation)
{
    const FileKind kind = fileKind(file);
    if (kind != RefFile && kind != BundleFile) {
        return;
    }

    Task task;
    task.title = i18nc("@info:status", "Installing %1", file.fileName());
    task.doneMessage = i18nc("@info", "Installed %1", file.fileName());

    // Picked files live on the document portal's FUSE mount under /run/user/…/doc, which only
    // the user can read. A .flatpakref is read by the CLI as the user, but a bundle installed
    // system-wide is opened by Flatpak's system helper, running as root, which the mount turns
    // away. So bundles are installed from their real location, or from a copy when the portal
    // cannot tell where that is.
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QString source = path;
    if (kind == BundleFile) {
        source = Host::hostPath(path);
        if (source.isEmpty()) {
            const QString folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/bundles");
            source = folder + QLatin1Char('/') + QFileInfo(path).fileName();

            TaskStep copy;
            copy.label = i18nc("@info:status", "Preparing the bundle");
            copy.work = [path, folder, source] {
                QFile::remove(source);
                if (!QDir().mkpath(folder) || !QFile::copy(path, source)) {
                    return i18nc("@info", "Could not copy %1 to %2", path, folder);
                }
                return QString();
            };
            task.steps << copy;
            task.finished = [source](bool) {
                QFile::remove(source);
            };
        }
    }

    TaskStep step = confirmedStep(QStringLiteral("install"), installation);
    step.label = i18nc("@info:status", "Installing");
    step.command << (kind == RefFile ? QStringLiteral("--from") : QStringLiteral("--bundle")) << source;
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::addRemote(const QString &installation, const QString &name, const QString &title, const QString &location)
{
    QStringList arguments;
    if (!title.isEmpty()) {
        arguments << QStringLiteral("--title=") + title;
    }
    const QUrl url = QUrl::fromUserInput(location);
    if (url.isLocalFile()) {
        arguments << QStringLiteral("--from") << name << url.toLocalFile();
    } else {
        arguments << name << location;
    }

    const QString shown = title.isEmpty() ? name : title;
    TaskQueue::instance()->enqueue({
        .title = i18nc("@info:status", "Adding %1", shown),
        .doneMessage = i18nc("@info", "Added %1", shown),
        .steps = {plainStep(QStringLiteral("remote-add"), installation, arguments)},
    });
}

void FlatpakBackend::removeRemote(const QString &installation, const QString &name)
{
    TaskQueue::instance()->enqueue({
        .title = i18nc("@info:status", "Removing %1", name),
        .doneMessage = i18nc("@info", "Removed %1", name),
        .steps = {plainStep(QStringLiteral("remote-delete"), installation, {QStringLiteral("--force"), name})},
    });
}

void FlatpakBackend::setRemoteEnabled(const QString &installation, const QString &name, bool enabled)
{
    TaskQueue::instance()->enqueue({
        .title = enabled ? i18nc("@info:status", "Enabling %1", name) : i18nc("@info:status", "Disabling %1", name),
        .doneMessage = enabled ? i18nc("@info", "Enabled %1", name) : i18nc("@info", "Disabled %1", name),
        .steps = {plainStep(QStringLiteral("remote-modify"), installation, {enabled ? QStringLiteral("--enable") : QStringLiteral("--disable"), name})},
    });
}

void FlatpakBackend::trashUserData(const QStringList &paths)
{
    if (paths.isEmpty()) {
        return;
    }
    TaskQueue::instance()->enqueue({
        .title = i18ncp("@info:status", "Trashing user data of %1 app", "Trashing user data of %1 apps", paths.size()),
        .doneMessage = i18ncp("@info", "Moved user data of %1 app to the trash", "Moved user data of %1 apps to the trash", paths.size()),
        .steps = {trashStep(paths)},
    });
}

void FlatpakBackend::createSnapshots(const QStringList &appIds, const QString &name)
{
    for (const QString &appId : appIds) {
        const QString dataPath = Host::userDataPath(appId);
        if (!QFileInfo(dataPath).isDir()) {
            continue;
        }
        const QList<Package> &packages = m_packages->packages();
        const auto app = std::find_if(packages.cbegin(), packages.cend(), [&appId](const Package &p) {
            return p.appId == appId && !p.isRuntime;
        });
        const bool installed = app != packages.cend();
        Task task = Snapshots::createTask(appId, installed ? app->name : appId, installed ? app->version : QString(), name, m_userData->sizeOf({dataPath}));
        task.finished = [this](bool) {
            m_snapshotApps->refreshCounts();
            Q_EMIT snapshotsChanged();
        };
        TaskQueue::instance()->enqueue(std::move(task));
    }
}

void FlatpakBackend::applySnapshot(const QString &appId, const QString &archive)
{
    Task task = Snapshots::applyTask(appId, archive);
    task.finished = [this, appId](bool) {
        m_userData->invalidate(Host::userDataPath(appId));
        Q_EMIT snapshotsChanged();
    };
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::trashSnapshots(const QStringList &archives)
{
    if (archives.isEmpty()) {
        return;
    }
    Task task = Snapshots::trashTask(archives);
    task.finished = [this](bool) {
        m_snapshotApps->refreshCounts();
        Q_EMIT snapshotsChanged();
    };
    TaskQueue::instance()->enqueue(std::move(task));
}

QString FlatpakBackend::installationName(const QString &installation) const
{
    for (const Installation &i : m_installations) {
        if (i.id == installation) {
            return i.displayName;
        }
    }
    return installation;
}

QString FlatpakBackend::formatSize(qint64 bytes) const
{
    return Host::formatSize(bytes);
}

void FlatpakBackend::openFolder(const QString &path) const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void FlatpakBackend::copyToClipboard(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}

bool FlatpakBackend::exists(const QString &path) const
{
    return QFileInfo::exists(path);
}

QString FlatpakBackend::dataPathFor(const QString &appId) const
{
    return Host::userDataPath(appId);
}
