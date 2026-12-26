// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

class QProcess;

/// Helpers for running commands on the host, through flatpak-spawn when sandboxed
namespace Host
{
using Environment = QMap<QString, QString>;

struct Result {
    int exitCode = -1;
    bool crashed = false;
    QString out = {};
    QString err = {};

    bool ok() const
    {
        return !crashed && exitCode == 0;
    }
    /// The most useful error text, falling back to stdout when stderr is empty
    QString errorText() const;
};

/// Whether Depot is running inside a Flatpak sandbox
bool isSandboxed();

/// Prepares a process that runs `command` on the host, or locally when `onHost` is false
void prepare(QProcess &process, const QStringList &command, const Environment &env = {}, bool onHost = true);

/// Runs a host command to completion, blocking the calling thread; meant for worker threads
Result run(const QStringList &command, const Environment &env = {});

/// Runs a host command without waiting for it
bool startDetached(const QStringList &command);

/// The flatpak CLI flag selecting an installation
QString installationFlag(const QString &installation);

/// The flatpak CLI with an installation flag already added, e.g. {"flatpak", "uninstall", "--user"}
QStringList flatpak(const QString &subcommand, const QString &installation = {});

/// The real location on the host of a file the sandbox sees through the document portal, such as a
/// file picked in a file dialog. Other paths come back unchanged, and an empty string means the
/// portal could not tell
QString hostPath(const QString &path);

/// Moves files or folders to the trash, through the Trash portal when sandboxed. Missing paths are
/// skipped, and the result holds one line per path that could not be trashed
QString trash(const QStringList &paths);

/// The lines of a command's output, without empty ones
QStringList lines(const QString &output);

/// Root folder holding per app user data, ~/.var/app
QString userDataRoot();

/// The folder in it that holds the user data of one app
QString userDataPath(const QString &appId);

/// The total size of a file or folder, without following symlinks
qint64 diskUsage(const QString &path);

/// Formats a byte count for display
QString formatSize(qint64 bytes);

/// Parses sizes like "348.2 kB" as printed by the flatpak CLI
qint64 parseSize(const QString &text);
}
