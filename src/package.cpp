// SPDX-License-Identifier: MPL-2.0

#include "package.h"

#include "host.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

namespace
{
QString column(const QStringList &columns, qsizetype index)
{
    const QString value = columns.value(index).trimmed();
    return value == QLatin1String("-") ? QString() : value;
}
}

QString Package::fullRef() const
{
    return (isRuntime ? QStringLiteral("runtime/") : QStringLiteral("app/")) + ref;
}

QString Package::key() const
{
    return keyFor(installation, fullRef());
}

QString Package::keyFor(const QString &installation, const QString &fullRef)
{
    return installation + QLatin1Char(':') + fullRef;
}

QString Package::dataPath() const
{
    return Host::userDataRoot() + QLatin1Char('/') + appId;
}

QString Package::listColumns()
{
    return QStringLiteral("--columns=name,application,version,branch,arch,origin,installation,ref,size,options,runtime");
}

bool Package::parse(const QString &line, bool runtime, Package &out)
{
    const QStringList columns = line.split(QLatin1Char('\t'));
    if (columns.size() < 10) {
        return false;
    }

    out = Package();
    out.appId = column(columns, 1);
    out.name = column(columns, 0);
    if (out.name.isEmpty()) {
        out.name = out.appId;
    }
    out.version = column(columns, 2);
    out.branch = column(columns, 3);
    out.arch = column(columns, 4);
    out.origin = column(columns, 5);
    out.ref = column(columns, 7);
    out.sizeText = column(columns, 8);
    out.size = Host::parseSize(out.sizeText);
    out.runtime = column(columns, 10);
    out.isRuntime = runtime;

    // Custom installations print as "Display Name (id)"
    const QString installation = column(columns, 6);
    static const QRegularExpression custom(QStringLiteral(R"(\(([^()]+)\)\s*$)"));
    const auto match = custom.match(installation);
    out.installation = match.hasMatch() ? match.captured(1) : installation;

    // Options are comma separated, except that end of life reasons may contain commas themselves
    const QString options = column(columns, 9);
    const qsizetype rebaseIndex = options.indexOf(QLatin1String("eol-rebase="));
    if (rebaseIndex >= 0) {
        out.isEol = true;
        out.eolRebase = options.mid(rebaseIndex + 11).section(QLatin1Char(','), 0, 0);
    }
    const qsizetype eolIndex = options.indexOf(QLatin1String("eol="));
    if (eolIndex >= 0) {
        out.isEol = true;
        QString reason = options.mid(eolIndex + 4);
        const qsizetype end = reason.indexOf(QLatin1String(",eol-rebase="));
        if (end >= 0) {
            reason.truncate(end);
        }
        out.eolReason = reason;
    }

    return !out.appId.isEmpty() && !out.ref.isEmpty();
}

QString Remote::listColumns()
{
    return QStringLiteral("--columns=name,title,url,options,priority,comment,homepage");
}

bool Remote::parse(const QString &line, const QString &installation, Remote &out)
{
    const QStringList columns = line.split(QLatin1Char('\t'));
    if (columns.size() < 4 || column(columns, 0).isEmpty()) {
        return false;
    }

    out = Remote();
    out.name = column(columns, 0);
    out.title = column(columns, 1);
    if (out.title.isEmpty()) {
        out.title = out.name;
    }
    out.url = column(columns, 2);
    out.installation = installation;
    const QStringList options = column(columns, 3).split(QLatin1Char(','), Qt::SkipEmptyParts);
    out.disabled = options.contains(QLatin1String("disabled"));
    out.noEnumerate = options.contains(QLatin1String("no-enumerate"));
    out.noGpgVerify = options.contains(QLatin1String("no-gpg-verify"));
    bool ok = false;
    const int priority = column(columns, 4).toInt(&ok);
    out.priority = ok ? priority : 1;
    out.comment = column(columns, 5);
    out.homepage = column(columns, 6);
    return true;
}

bool patternMatches(const QString &pattern, const Package &package)
{
    const QString trimmed = pattern.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    // A bare pattern names an id, otherwise it is matched against the full ref from the start
    const bool hasKind = trimmed.startsWith(QLatin1String("app/")) || trimmed.startsWith(QLatin1String("runtime/"));
    const QString subject = trimmed.contains(QLatin1Char('/')) ? (hasKind ? package.fullRef() : package.ref) : package.appId;

    const QRegularExpression regex(QRegularExpression::wildcardToRegularExpression(trimmed, QRegularExpression::UnanchoredWildcardConversion));
    const auto match = regex.match(subject);
    if (!match.hasMatch() || match.capturedStart() != 0) {
        return false;
    }
    // Partial refs such as "runtime/org.kde.Sdk" cover every arch and branch
    return match.capturedLength() == subject.size() || subject.at(match.capturedLength()) == QLatin1Char('/');
}

namespace
{
const QStringList &iconSizes()
{
    static const QStringList sizes{
        QStringLiteral("scalable"),
        QStringLiteral("512x512"),
        QStringLiteral("256x256"),
        QStringLiteral("128x128"),
        QStringLiteral("96x96"),
        QStringLiteral("64x64"),
        QStringLiteral("48x48"),
        QStringLiteral("32x32"),
    };
    return sizes;
}

/// Finds a named icon among the icons exported by the installations, preferring larger sizes
QString findIcon(const QString &name, const QList<Installation> &installations)
{
    for (const Installation &installation : installations) {
        const QString base = installation.path + QStringLiteral("/exports/share/icons/hicolor/");
        for (const QString &size : iconSizes()) {
            const QString stem = base + size + QStringLiteral("/apps/") + name;
            for (const auto *suffix : {".svg", ".png"}) {
                const QString path = stem + QLatin1String(suffix);
                if (QFileInfo::exists(path)) {
                    return path;
                }
            }
        }
    }
    return {};
}

/// The Icon key of the launcher an app exports under its own id, if it has one
QString launcherIcon(const QString &appId, const QList<Installation> &installations)
{
    for (const Installation &installation : installations) {
        QFile file(installation.path + QStringLiteral("/exports/share/applications/") + appId + QStringLiteral(".desktop"));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        bool inMainGroup = false;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                inMainGroup = line == QLatin1String("[Desktop Entry]");
            } else if (inMainGroup && line.startsWith(QLatin1String("Icon="))) {
                return line.mid(5).trimmed();
            }
        }
    }
    return {};
}
}

QString exportedIcon(const QString &appId, const QList<Installation> &installations)
{
    // Apps such as LibreOffice name their launcher icon differently from their id
    // (org.libreoffice.LibreOffice.startcenter), so the launcher is asked first
    const QString named = launcherIcon(appId, installations);
    if (named.startsWith(QLatin1Char('/')) && QFileInfo::exists(named)) {
        return QUrl::fromLocalFile(named).toString();
    }
    for (const QString &name : {named, appId}) {
        if (name.isEmpty()) {
            continue;
        }
        const QString path = findIcon(name, installations);
        if (!path.isEmpty()) {
            return QUrl::fromLocalFile(path).toString();
        }
    }

    // Otherwise any icon the app exports under its id will do, such as org.example.App.main
    for (const Installation &installation : installations) {
        const QString base = installation.path + QStringLiteral("/exports/share/icons/hicolor/");
        for (const QString &size : iconSizes()) {
            const QDir dir(base + size + QStringLiteral("/apps"));
            const QStringList found = dir.entryList({appId + QStringLiteral(".*.svg"), appId + QStringLiteral(".*.png")}, QDir::Files, QDir::Name);
            if (!found.isEmpty()) {
                return QUrl::fromLocalFile(dir.filePath(found.first())).toString();
            }
        }
    }
    return {};
}
