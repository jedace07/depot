// SPDX-License-Identifier: MPL-2.0

#include "flatpakbackend.h"

#include "host.h"
#include "packagemodel.h"
#include "remotemodel.h"
#include "snapshotmodel.h"
#include "taskqueue.h"
#include "userdatamodel.h"

#include <KLocalizedString>

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QThreadPool>
#include <QtConcurrentRun>

#include <atomic>
#include <memory>

namespace
{
/// Snapshots compress to roughly this fraction of the data, used to estimate progress
constexpr double SnapshotRatio = 2.2;

QList<Installation> readInstallations()
{
    QList<Installation> result{
        {QStringLiteral("user"), i18nc("@item flatpak installation", "User"), QDir::homePath() + QStringLiteral("/.local/share/flatpak")},
        {QStringLiteral("system"), i18nc("@item flatpak installation", "System"), QStringLiteral("/var/lib/flatpak")},
    };

    // Custom installations are configured on the host, which the sandbox sees under /run/host
    const QString configDir = Host::isSandboxed() ? QStringLiteral("/run/host/etc/flatpak/installations.d") : QStringLiteral("/etc/flatpak/installations.d");
    static const QRegularExpression header(QStringLiteral(R"re(^\[Installation\s+"([^"]+)"\]\s*$)re"));

    const QDir dir(configDir);
    for (const QString &fileName : dir.entryList({QStringLiteral("*.conf")}, QDir::Files, QDir::Name)) {
        QFile file(dir.filePath(fileName));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        Installation *current = nullptr;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (const auto match = header.match(line); match.hasMatch()) {
                result << Installation{match.captured(1), match.captured(1), {}};
                current = &result.last();
            } else if (current && line.startsWith(QLatin1String("Path="))) {
                current->path = line.mid(5);
            } else if (current && line.startsWith(QLatin1String("DisplayName="))) {
                current->displayName = line.mid(12);
            }
        }
    }
    return result;
}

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

QStringList lines(const QString &text)
{
    return text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

QString localPath(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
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
        if (TaskQueue::instance()->busy()) {
            return; // The task reloads once it is over
        }
        reload();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchInstallations();
        m_changeTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchInstallations();
        m_changeTimer.start();
    });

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
            {QStringLiteral("path"), installation.path},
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

bool FlatpakBackend::sandboxed() const
{
    return Host::isSandboxed();
}

QString FlatpakBackend::snapshotsFolder() const
{
    return Snapshots::root();
}

void FlatpakBackend::addPendingFiles(const QList<QUrl> &files)
{
    m_pendingFiles << files;
    Q_EMIT pendingFilesChanged();
}

void FlatpakBackend::clearPendingFiles()
{
    m_pendingFiles.clear();
    Q_EMIT pendingFilesChanged();
}

void FlatpakBackend::reload(bool remeasure)
{
    m_remeasure = m_remeasure || remeasure;
    if (m_loading) {
        m_reloadQueued = true;
        return;
    }
    m_loading = true;
    Q_EMIT loadingChanged();

    QtConcurrent::run(&FlatpakBackend::load).then(this, [this](LoadResult result) {
        applyLoad(std::move(result));
    });
}

FlatpakBackend::LoadResult FlatpakBackend::load()
{
    LoadResult result;
    result.installations = readInstallations();

    // Every command is independent, so they run side by side on a private pool
    QThreadPool pool;
    pool.setMaxThreadCount(8);
    auto runAsync = [&pool](const QStringList &command) {
        return QtConcurrent::run(&pool, [command] {
            return Host::run(command);
        });
    };

    auto apps = runAsync(Host::flatpak(QStringLiteral("list")) << QStringLiteral("--app") << Package::listColumns());
    auto runtimes = runAsync(Host::flatpak(QStringLiteral("list")) << QStringLiteral("--runtime") << Package::listColumns());

    struct PerInstallation {
        QFuture<Host::Result> remotes;
        QFuture<Host::Result> masks;
        QFuture<Host::Result> pins;
    };
    QList<PerInstallation> perInstallation;
    for (const Installation &installation : std::as_const(result.installations)) {
        perInstallation << PerInstallation{
            runAsync(Host::flatpak(QStringLiteral("remotes"), installation.id) << QStringLiteral("--show-disabled") << Remote::listColumns()),
            runAsync(Host::flatpak(QStringLiteral("mask"), installation.id)),
            runAsync(Host::flatpak(QStringLiteral("pin"), installation.id)),
        };
    }

    const Host::Result appList = apps.result();
    const Host::Result runtimeList = runtimes.result();
    if (!appList.ok() || !runtimeList.ok()) {
        result.error = !appList.ok() ? appList.errorText() : runtimeList.errorText();
        return result;
    }

    for (const auto &[output, isRuntime] : {std::pair{appList.out, false}, std::pair{runtimeList.out, true}}) {
        for (const QString &line : lines(output)) {
            Package package;
            if (Package::parse(line, isRuntime, package)) {
                result.packages << package;
            }
        }
    }

    QHash<QString, QStringList> masks;
    QHash<QString, QStringList> pins;
    for (qsizetype i = 0; i < result.installations.size(); ++i) {
        const QString &id = result.installations.at(i).id;
        // An installation without any configuration fails here, which just means it has nothing
        const Host::Result remotes = perInstallation[i].remotes.result();
        if (remotes.ok()) {
            for (const QString &line : lines(remotes.out)) {
                Remote remote;
                if (Remote::parse(line, id, remote)) {
                    result.remotes << remote;
                }
            }
        }
        const Host::Result mask = perInstallation[i].masks.result();
        if (mask.ok()) {
            masks.insert(id, lines(mask.out));
        }
        const Host::Result pin = perInstallation[i].pins.result();
        if (pin.ok()) {
            pins.insert(id, lines(pin.out));
        }
    }

    QHash<QString, int> dependents;
    for (const Package &p : std::as_const(result.packages)) {
        if (!p.isRuntime && !p.runtime.isEmpty()) {
            ++dependents[p.runtime];
        }
    }

    for (Package &p : result.packages) {
        const auto matches = [&p](const QStringList &patterns) {
            return std::any_of(patterns.cbegin(), patterns.cend(), [&p](const QString &pattern) {
                return patternMatches(pattern, p);
            });
        };
        p.isMasked = matches(masks.value(p.installation));
        p.isPinned = p.isRuntime && matches(pins.value(p.installation));
        p.dependents = dependents.value(p.ref);
        if (!p.isRuntime) {
            p.icon = exportedIcon(p.appId, result.installations);
            p.hasData = QFileInfo::exists(p.dataPath());
        }
    }

    for (Remote &r : result.remotes) {
        r.packages = int(std::count_if(result.packages.cbegin(), result.packages.cend(), [&r](const Package &p) {
            return p.origin == r.name && p.installation == r.installation;
        }));
    }

    return result;
}

void FlatpakBackend::applyLoad(LoadResult result)
{
    m_loadError = result.error;
    if (result.error.isEmpty()) {
        m_installations = std::move(result.installations);
        Q_EMIT installationsChanged();
        m_packages->setPackages(std::move(result.packages));
        m_remotes->setRemotes(std::move(result.remotes));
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

        QStringList output = lines(result.out);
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
        for (const QString &line : lines(result.out)) {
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
                paths << Host::userDataRoot() + QLatin1Char('/') + appId;
            }
        }
        if (!paths.isEmpty()) {
            TaskStep step;
            step.label = i18nc("@info:status", "Moving user data to the trash");
            step.work = [paths] {
                return Host::trash(paths);
            };
            task.steps << step;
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
    Task task;
    task.title = masked ? i18nc("@info:status", "Disabling updates for %1", package->name) : i18nc("@info:status", "Enabling updates for %1", package->name);
    task.doneMessage = masked ? i18nc("@info", "Updates disabled for %1", package->name) : i18nc("@info", "Updates enabled for %1", package->name);
    TaskStep step;
    step.command = Host::flatpak(QStringLiteral("mask"), package->installation);
    if (!masked) {
        step.command << QStringLiteral("--remove");
    }
    step.command << package->appId;
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::setPinned(const QString &key, bool pinned)
{
    const Package *package = m_packages->find(key);
    if (!package || !package->isRuntime) {
        return;
    }
    Task task;
    task.title = pinned ? i18nc("@info:status", "Pinning %1", package->name) : i18nc("@info:status", "Unpinning %1", package->name);
    task.doneMessage = pinned ? i18nc("@info", "Pinned %1", package->name) : i18nc("@info", "Unpinned %1", package->name);
    TaskStep step;
    step.command = Host::flatpak(QStringLiteral("pin"), package->installation);
    if (!pinned) {
        step.command << QStringLiteral("--remove");
    }
    step.command << package->fullRef();
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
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

    // Masked refs are skipped by updates, so the mask is lifted for the switch
    if (package->isMasked) {
        TaskStep unmask;
        unmask.command = Host::flatpak(QStringLiteral("mask"), package->installation) << QStringLiteral("--remove") << package->appId;
        task.steps << unmask;
    }

    TaskStep update = confirmedStep(QStringLiteral("update"), package->installation);
    update.label = i18nc("@info:status", "Downloading");
    update.command << QStringLiteral("--commit=") + commit << package->fullRef();
    task.steps << update;

    if (mask || package->isMasked) {
        TaskStep remask;
        remask.command = Host::flatpak(QStringLiteral("mask"), package->installation) << package->appId;
        task.steps << remask;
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

QString FlatpakBackend::fileKind(const QUrl &file) const
{
    const QString name = file.fileName().toLower();
    if (name.endsWith(QLatin1String(".flatpakref"))) {
        return QStringLiteral("ref");
    }
    if (name.endsWith(QLatin1String(".flatpakrepo"))) {
        return QStringLiteral("repo");
    }
    if (name.endsWith(QLatin1String(".flatpak"))) {
        return QStringLiteral("bundle");
    }
    return {};
}

QString FlatpakBackend::fileName(const QUrl &file) const
{
    return file.fileName();
}

void FlatpakBackend::installFile(const QUrl &file, const QString &installation)
{
    const QString kind = fileKind(file);
    if (kind != QLatin1String("ref") && kind != QLatin1String("bundle")) {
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
    const QString path = localPath(file);
    QString source = path;
    if (kind == QLatin1String("bundle")) {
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
    step.command << (kind == QLatin1String("ref") ? QStringLiteral("--from") : QStringLiteral("--bundle")) << source;
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::addRemote(const QString &installation, const QString &name, const QString &title, const QString &location)
{
    Task task;
    const QString shown = title.isEmpty() ? name : title;
    task.title = i18nc("@info:status", "Adding %1", shown);
    task.doneMessage = i18nc("@info", "Added %1", shown);
    TaskStep step;
    step.command = Host::flatpak(QStringLiteral("remote-add"), installation);
    if (!title.isEmpty()) {
        step.command << QStringLiteral("--title=") + title;
    }
    const QUrl url = QUrl::fromUserInput(location);
    const bool localFile = url.isLocalFile();
    if (localFile) {
        step.command << QStringLiteral("--from");
    }
    step.command << name << (localFile ? url.toLocalFile() : location);
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::removeRemote(const QString &installation, const QString &name)
{
    Task task;
    task.title = i18nc("@info:status", "Removing %1", name);
    task.doneMessage = i18nc("@info", "Removed %1", name);
    TaskStep step;
    step.command = Host::flatpak(QStringLiteral("remote-delete"), installation) << QStringLiteral("--force") << name;
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::setRemoteEnabled(const QString &installation, const QString &name, bool enabled)
{
    Task task;
    task.title = enabled ? i18nc("@info:status", "Enabling %1", name) : i18nc("@info:status", "Disabling %1", name);
    task.doneMessage = enabled ? i18nc("@info", "Enabled %1", name) : i18nc("@info", "Disabled %1", name);
    TaskStep step;
    step.command = Host::flatpak(QStringLiteral("remote-modify"), installation)
        << (enabled ? QStringLiteral("--enable") : QStringLiteral("--disable")) << name;
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

QVariantList FlatpakBackend::popularRemotes() const
{
    const auto remote = [](const QString &name, const QString &title, const QString &url, const QString &description) {
        return QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("title"), title},
            {QStringLiteral("url"), url},
            {QStringLiteral("description"), description},
        };
    };
    return {
        remote(QStringLiteral("flathub"),
               QStringLiteral("Flathub"),
               QStringLiteral("https://dl.flathub.org/repo/flathub.flatpakrepo"),
               i18nc("@info", "Central repository of Flatpak applications")),
        remote(QStringLiteral("flathub-beta"),
               QStringLiteral("Flathub Beta"),
               QStringLiteral("https://flathub.org/beta-repo/flathub-beta.flatpakrepo"),
               i18nc("@info", "Beta builds of Flatpak applications")),
        remote(QStringLiteral("fedora"),
               QStringLiteral("Fedora"),
               QStringLiteral("oci+https://registry.fedoraproject.org"),
               i18nc("@info", "Flatpaks packaged by Fedora Linux")),
        remote(QStringLiteral("appcenter"),
               QStringLiteral("AppCenter"),
               QStringLiteral("https://flatpak.elementary.io/repo.flatpakrepo"),
               i18nc("@info", "The open source, pay-what-you-want app store from elementary")),
        remote(QStringLiteral("gnome-nightly"),
               QStringLiteral("GNOME Nightly"),
               QStringLiteral("https://nightly.gnome.org/gnome-nightly.flatpakrepo"),
               i18nc("@info", "The latest beta GNOME apps and runtimes")),
        remote(QStringLiteral("webkit-sdk"),
               QStringLiteral("WebKit Developer SDK"),
               QStringLiteral("https://software.igalia.com/flatpak-refs/webkit-sdk.flatpakrepo"),
               i18nc("@info", "Central repository of the WebKit Developer and Runtime SDK")),
    };
}

void FlatpakBackend::trashUserData(const QStringList &paths)
{
    if (paths.isEmpty()) {
        return;
    }
    Task task;
    task.title = i18ncp("@info:status", "Trashing user data of %1 app", "Trashing user data of %1 apps", paths.size());
    task.doneMessage = i18ncp("@info", "Moved user data of %1 app to the trash", "Moved user data of %1 apps to the trash", paths.size());
    TaskStep step;
    step.work = [paths] {
        return Host::trash(paths);
    };
    task.steps << step;
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::createSnapshots(const QStringList &appIds, const QString &name)
{
    for (const QString &appId : appIds) {
        const QString dataPath = Host::userDataRoot() + QLatin1Char('/') + appId;
        if (!QFileInfo(dataPath).isDir()) {
            continue;
        }

        QString version;
        QString appName = appId;
        for (const Package &p : m_packages->packages()) {
            if (p.appId == appId && !p.isRuntime) {
                version = p.version;
                appName = p.name;
                break;
            }
        }
        version.replace(QLatin1Char('/'), QLatin1Char('-'));

        const QString folder = Snapshots::root() + QLatin1Char('/') + appId;
        const QString archive =
            QStringLiteral("%1/%2_%3.tar.zst").arg(folder, QString::number(QDateTime::currentSecsSinceEpoch()), version.isEmpty() ? QStringLiteral("unknown") : version);
        const qint64 dataSize = m_userData->sizeOf({dataPath});

        Task task;
        task.title = i18nc("@info:status", "Creating a snapshot of %1", appName);
        task.doneMessage = i18nc("@info", "Created a snapshot of %1", appName);
        task.reloadAfter = false;

        TaskStep prepare;
        prepare.work = [folder] {
            return QDir().mkpath(folder) ? QString() : i18nc("@info", "Could not create the folder %1", folder);
        };
        task.steps << prepare;

        TaskStep compress;
        compress.label = i18nc("@info:status", "Compressing");
        compress.command = {QStringLiteral("tar"), QStringLiteral("--zstd"), QStringLiteral("-cf"), archive, QStringLiteral("-C"), dataPath, QStringLiteral(".")};
        compress.onHost = false;
        compress.progress = TaskStep::Progress::Path;
        compress.progressPath = archive;
        compress.expectedSize = qint64(double(dataSize) / SnapshotRatio);
        task.steps << compress;

        TaskStep info;
        info.work = [archive, name] {
            return Snapshots::writeInfo(archive, name) ? QString() : i18nc("@info", "Could not save the snapshot name");
        };
        task.steps << info;

        task.cleanup = [archive] {
            QFile::remove(archive);
            QFile::remove(archive.chopped(int(qstrlen(".tar.zst"))) + QStringLiteral(".json"));
        };
        task.finished = [this](bool) {
            m_snapshotApps->refreshCounts();
            Q_EMIT snapshotsChanged();
        };
        TaskQueue::instance()->enqueue(std::move(task));
    }
}

void FlatpakBackend::applySnapshot(const QString &appId, const QString &archive)
{
    const QString dataPath = Host::userDataRoot() + QLatin1Char('/') + appId;
    auto extracting = std::make_shared<std::atomic_bool>(false);

    Task task;
    task.title = i18nc("@info:status", "Applying a snapshot of %1", appId);
    task.doneMessage = i18nc("@info", "Applied a snapshot of %1", appId);

    TaskStep prepare;
    prepare.label = i18nc("@info:status", "Moving current user data to the trash");
    prepare.work = [dataPath, extracting] {
        const QString error = Host::trash({dataPath});
        if (!error.isEmpty()) {
            return error;
        }
        if (!QDir().mkpath(dataPath)) {
            return i18nc("@info", "Could not create the folder %1", dataPath);
        }
        extracting->store(true);
        return QString();
    };
    task.steps << prepare;

    TaskStep extract;
    extract.label = i18nc("@info:status", "Extracting");
    extract.command = {QStringLiteral("tar"), QStringLiteral("--zstd"), QStringLiteral("-xf"), archive, QStringLiteral("-C"), dataPath};
    extract.onHost = false;
    extract.progress = TaskStep::Progress::Path;
    extract.progressPath = dataPath;
    extract.expectedSize = qint64(double(QFileInfo(archive).size()) * SnapshotRatio);
    task.steps << extract;

    // The previous data is already in the trash, so only a half extracted snapshot is removed
    task.cleanup = [dataPath, extracting] {
        if (extracting->load()) {
            QDir(dataPath).removeRecursively();
        }
    };
    task.finished = [this, dataPath](bool) {
        m_userData->invalidate(dataPath);
        Q_EMIT snapshotsChanged();
    };
    TaskQueue::instance()->enqueue(std::move(task));
}

void FlatpakBackend::trashSnapshots(const QStringList &archives)
{
    if (archives.isEmpty()) {
        return;
    }
    QStringList paths;
    for (const QString &archive : archives) {
        paths << archive << archive.chopped(int(qstrlen(".tar.zst"))) + QStringLiteral(".json");
    }

    Task task;
    task.title = i18ncp("@info:status", "Trashing %1 snapshot", "Trashing %1 snapshots", archives.size());
    task.doneMessage = i18ncp("@info", "Moved %1 snapshot to the trash", "Moved %1 snapshots to the trash", archives.size());
    task.reloadAfter = false;
    TaskStep step;
    step.work = [paths] {
        return Host::trash(paths);
    };
    task.steps << step;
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

void FlatpakBackend::openUrl(const QUrl &url) const
{
    QDesktopServices::openUrl(url);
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
    return Host::userDataRoot() + QLatin1Char('/') + appId;
}
