// SPDX-License-Identifier: MPL-2.0

#include "host.h"

#include <KFormat>
#include <KLocalizedString>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>

#include <filesystem>

#include <fcntl.h>
#include <unistd.h>

namespace Host
{
QString Result::errorText() const
{
    const QString text = err.trimmed().isEmpty() ? out.trimmed() : err.trimmed();
    if (!text.isEmpty()) {
        return text;
    }
    if (crashed) {
        return QStringLiteral("The process stopped unexpectedly");
    }
    return QStringLiteral("The process exited with code %1").arg(exitCode);
}

bool isSandboxed()
{
    static const bool sandboxed = QFile::exists(QStringLiteral("/.flatpak-info"));
    return sandboxed;
}

void prepare(QProcess &process, const QStringList &command, const Environment &env, bool onHost)
{
    Q_ASSERT(!command.isEmpty());

    if (onHost && isSandboxed()) {
        QStringList args{QStringLiteral("--host")};
        for (auto it = env.cbegin(); it != env.cend(); ++it) {
            args << QStringLiteral("--env=%1=%2").arg(it.key(), it.value());
        }
        args << command;
        process.setProgram(QStringLiteral("flatpak-spawn"));
        process.setArguments(args);
        return;
    }

    if (!env.isEmpty()) {
        auto environment = QProcessEnvironment::systemEnvironment();
        for (auto it = env.cbegin(); it != env.cend(); ++it) {
            environment.insert(it.key(), it.value());
        }
        process.setProcessEnvironment(environment);
    }
    process.setProgram(command.first());
    process.setArguments(command.mid(1));
}

Result run(const QStringList &command, const Environment &env, bool onHost, int timeoutMs)
{
    QProcess process;
    prepare(process, command, env, onHost);
    process.start();

    Result result;
    if (!process.waitForStarted()) {
        result.err = process.errorString();
        return result;
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished();
        result.err = QStringLiteral("Timed out waiting for %1").arg(command.join(QLatin1Char(' ')));
        return result;
    }

    result.exitCode = process.exitCode();
    result.crashed = process.exitStatus() == QProcess::CrashExit;
    result.out = QString::fromUtf8(process.readAllStandardOutput());
    result.err = QString::fromUtf8(process.readAllStandardError());
    return result;
}

bool startDetached(const QStringList &command)
{
    QProcess process;
    prepare(process, command);
    return process.startDetached();
}

QString installationFlag(const QString &installation)
{
    if (installation == QLatin1String("user") || installation == QLatin1String("system")) {
        return QStringLiteral("--") + installation;
    }
    return QStringLiteral("--installation=") + installation;
}

QStringList flatpak(const QString &subcommand, const QString &installation)
{
    QStringList command{QStringLiteral("flatpak"), subcommand};
    if (!installation.isEmpty()) {
        command << installationFlag(installation);
    }
    return command;
}

QString hostPath(const QString &path)
{
    // Documents show up as /run/user/<uid>/doc/<id>/<name>, or under /run/flatpak/doc in older sandboxes
    static const QRegularExpression documentPath(QStringLiteral(R"(^/run/(?:user/\d+|flatpak)/doc/([^/]+)/[^/]+(/.*)?$)"));
    const auto match = documentPath.match(path);
    if (!isSandboxed() || !match.hasMatch()) {
        return path;
    }

    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Documents"),
                                                          QStringLiteral("/org/freedesktop/portal/documents"),
                                                          QStringLiteral("org.freedesktop.portal.Documents"),
                                                          QStringLiteral("GetHostPaths"));
    const QString id = match.captured(1);
    message << QStringList{id};
    const QDBusMessage reply = QDBusConnection::sessionBus().call(message);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return {};
    }

    QMap<QString, QByteArray> paths;
    reply.arguments().constFirst().value<QDBusArgument>() >> paths;
    QByteArray found = paths.value(id);
    // The portal sends paths as NUL terminated byte strings
    if (found.endsWith('\0')) {
        found.chop(1);
    }
    return found.isEmpty() ? QString() : QString::fromLocal8Bit(found) + match.captured(2);
}

namespace
{
// Trashes one file or folder through the Trash portal, which only trashes what the sandbox can write
// to. Folders can't be opened for writing, so it gets an O_PATH fd and checks write access itself
QString trashWithPortal(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_PATH | O_CLOEXEC);
    if (fd < 0) {
        return QStringLiteral("%1: %2").arg(path, qt_error_string(errno));
    }
    // The D-Bus message holds its own duplicate of the fd
    const auto closeFd = qScopeGuard([fd] {
        ::close(fd);
    });

    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                          QStringLiteral("/org/freedesktop/portal/desktop"),
                                                          QStringLiteral("org.freedesktop.portal.Trash"),
                                                          QStringLiteral("TrashFile"));
    message << QVariant::fromValue(QDBusUnixFileDescriptor(fd));
    const QDBusMessage reply = QDBusConnection::sessionBus().call(message);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        return QStringLiteral("%1: %2").arg(path, reply.errorMessage());
    }
    // The portal answers 1 on success and 0 on any failure, without saying why
    if (reply.arguments().value(0).toUInt() != 1) {
        return i18nc("@info", "The trash portal could not move %1 to the trash", path);
    }
    return {};
}
}

QString trash(const QStringList &paths)
{
    QStringList errors;
    for (const QString &path : paths) {
        if (!QFileInfo::exists(path)) {
            continue;
        }
        // Inside the sandbox, Qt would trash into the sandboxed XDG data folder instead of the host's trash
        if (isSandboxed()) {
            const QString error = trashWithPortal(path);
            if (!error.isEmpty()) {
                errors << error;
            }
            continue;
        }
        QFile file(path);
        if (!file.moveToTrash()) {
            errors << QStringLiteral("%1: %2").arg(path, file.errorString());
        }
    }
    return errors.join(QLatin1Char('\n'));
}

QString userDataRoot()
{
    return QDir::homePath() + QStringLiteral("/.var/app");
}

qint64 diskUsage(const QString &path)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root(path.toStdString());

    const auto rootStatus = fs::symlink_status(root, ec);
    if (ec) {
        return 0;
    }
    if (fs::is_regular_file(rootStatus)) {
        return qint64(fs::file_size(root, ec));
    }
    if (!fs::is_directory(rootStatus)) {
        return 0;
    }

    qint64 total = 0;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    const fs::recursive_directory_iterator end;
    while (!ec && it != end) {
        const auto status = it->symlink_status(ec);
        if (!ec && fs::is_regular_file(status)) {
            const auto size = it->file_size(ec);
            if (!ec) {
                total += qint64(size);
            }
        }
        ec.clear();
        it.increment(ec);
    }
    return total;
}

QString formatSize(qint64 bytes)
{
    static const KFormat format;
    return format.formatByteSize(double(bytes), 1, KFormat::MetricBinaryDialect);
}

qint64 parseSize(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral(R"(([\d.,]+)\s*([kKMGTP]?))"));
    const auto match = pattern.match(text);
    if (!match.hasMatch()) {
        return 0;
    }

    QString number = match.captured(1);
    number.replace(QLatin1Char(','), QLatin1Char('.'));
    double value = number.toDouble();

    const QString unit = match.captured(2).toLower();
    static const QString units = QStringLiteral("kmgtp");
    const qsizetype power = unit.isEmpty() ? 0 : units.indexOf(unit) + 1;
    for (qsizetype i = 0; i < power; ++i) {
        value *= 1000.0;
    }
    return qint64(value);
}
}
