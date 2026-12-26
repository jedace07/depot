// SPDX-License-Identifier: MPL-2.0

#include "flatpakstate.h"

#include "host.h"

#include <KLocalizedString>

#include <QDir>
#include <QFileInfo>
#include <QThreadPool>
#include <QtConcurrentRun>

namespace
{
/// Lists the ids of the system installations, which only flatpak's shell completion does
QStringList listInstallationIds()
{
    const QString option = QStringLiteral("--installation=");
    const QString line = QStringLiteral("flatpak list ") + option;
    return {QStringLiteral("flatpak"), QStringLiteral("complete"), line, QString::number(line.size()), option};
}

/// The user and system installations, followed by the custom ones configured on the host. Both
/// commands list the default system installation and the custom ones in the same order, but only the
/// first includes any that can't be opened
QList<Installation> readInstallations(const QFuture<Host::Result> &pathList, const QFuture<Host::Result> &idList)
{
    QList<Installation> result{
        {QStringLiteral("user"), i18nc("@item flatpak installation", "User"), QDir::homePath() + QStringLiteral("/.local/share/flatpak")},
        {QStringLiteral("system"), i18nc("@item flatpak installation", "System"), QStringLiteral("/var/lib/flatpak")},
    };

    const QStringList paths = Host::lines(pathList.result().out);
    const QStringList ids = Host::lines(idList.result().out);
    for (qsizetype i = 0; i < ids.size(); ++i) {
        const QString id = ids.at(i).trimmed();
        if (id != QLatin1String("default")) {
            result << Installation{id, id, paths.size() == ids.size() ? paths.at(i) : QString()};
        }
    }
    return result;
}

/// Fills in what the listings leave out: masks, pins, icons, user data, and how things depend on each other
void fillInDetails(FlatpakState &state, const QHash<QString, QStringList> &masks, const QHash<QString, QStringList> &pins)
{
    QHash<QString, int> dependents;
    for (const Package &p : std::as_const(state.packages)) {
        if (!p.isRuntime && !p.runtime.isEmpty()) {
            ++dependents[p.runtime];
        }
    }

    for (Package &p : state.packages) {
        const auto matches = [&p](const QStringList &patterns) {
            return std::any_of(patterns.cbegin(), patterns.cend(), [&p](const QString &pattern) {
                return patternMatches(pattern, p);
            });
        };
        p.isMasked = matches(masks.value(p.installation));
        p.isPinned = p.isRuntime && matches(pins.value(p.installation));
        p.dependents = dependents.value(p.ref);
        if (!p.isRuntime) {
            p.icon = exportedIcon(p.appId, state.installations);
            p.hasData = QFileInfo::exists(p.dataPath());
        }
    }

    for (Remote &r : state.remotes) {
        r.packages = int(std::count_if(state.packages.cbegin(), state.packages.cend(), [&r](const Package &p) {
            return p.origin == r.name && p.installation == r.installation;
        }));
    }
}
}

FlatpakState FlatpakState::load()
{
    FlatpakState state;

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

    // The commands below need to know the installations, while the two above already run
    state.installations = readInstallations(runAsync({QStringLiteral("flatpak"), QStringLiteral("--installations")}), runAsync(listInstallationIds()));

    struct PerInstallation {
        QFuture<Host::Result> remotes;
        QFuture<Host::Result> masks;
        QFuture<Host::Result> pins;
    };
    QList<PerInstallation> perInstallation;
    for (const Installation &installation : std::as_const(state.installations)) {
        perInstallation << PerInstallation{
            runAsync(Host::flatpak(QStringLiteral("remotes"), installation.id) << QStringLiteral("--show-disabled") << Remote::listColumns()),
            runAsync(Host::flatpak(QStringLiteral("mask"), installation.id)),
            runAsync(Host::flatpak(QStringLiteral("pin"), installation.id)),
        };
    }

    const Host::Result appList = apps.result();
    const Host::Result runtimeList = runtimes.result();
    if (!appList.ok() || !runtimeList.ok()) {
        state.error = !appList.ok() ? appList.errorText() : runtimeList.errorText();
        return state;
    }

    for (const auto &[output, isRuntime] : {std::pair{appList.out, false}, std::pair{runtimeList.out, true}}) {
        for (const QString &line : Host::lines(output)) {
            if (const auto package = Package::parse(line, isRuntime)) {
                state.packages << *package;
            }
        }
    }

    QHash<QString, QStringList> masks;
    QHash<QString, QStringList> pins;
    for (qsizetype i = 0; i < state.installations.size(); ++i) {
        const QString &id = state.installations.at(i).id;
        // An installation without any configuration fails here, which just means it has nothing
        const Host::Result remotes = perInstallation[i].remotes.result();
        if (remotes.ok()) {
            for (const QString &line : Host::lines(remotes.out)) {
                if (const auto remote = Remote::parse(line, id)) {
                    state.remotes << *remote;
                }
            }
        }
        const Host::Result mask = perInstallation[i].masks.result();
        if (mask.ok()) {
            masks.insert(id, Host::lines(mask.out));
        }
        const Host::Result pin = perInstallation[i].pins.result();
        if (pin.ok()) {
            pins.insert(id, Host::lines(pin.out));
        }
    }

    fillInDetails(state, masks, pins);
    return state;
}
