// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

/// A Flatpak installation, such as "user", "system", or a custom one from installations.d
struct Installation {
    QString id;
    QString displayName;
    QString path;
};

/// An installed app or runtime, as listed by `flatpak list`
struct Package {
    QString name;
    QString appId;
    QString version;
    QString branch;
    QString arch;
    QString origin;
    QString installation;
    QString ref; // id/arch/branch, without the kind prefix
    QString sizeText;
    qint64 size = 0;
    QString runtime; // The ref of the runtime an app uses
    QString eolReason;
    QString eolRebase;
    QString icon;
    bool isRuntime = false;
    bool isEol = false;
    bool isMasked = false;
    bool isPinned = false;
    bool hasData = false;
    int dependents = 0; // How many installed apps use this runtime

    QString fullRef() const;
    QString key() const;
    QString dataPath() const;

    /// Parses one tab separated line of `flatpak list --columns=…`, see Package::listColumns
    static bool parse(const QString &line, bool runtime, Package &out);
    static QString listColumns();
    static QString keyFor(const QString &installation, const QString &fullRef);
};

/// A configured remote of an installation, as listed by `flatpak remotes`
struct Remote {
    QString name;
    QString title;
    QString url;
    QString installation;
    QString comment;
    QString homepage;
    int priority = 1;
    bool disabled = false;
    bool noEnumerate = false;
    bool noGpgVerify = false;
    int packages = 0; // How many installed packages come from this remote

    static QString listColumns();
    static bool parse(const QString &line, const QString &installation, Remote &out);
};

/// Matches a `flatpak mask` or `flatpak pin` pattern against a package
bool patternMatches(const QString &pattern, const Package &package);

/// Finds the icon an app exports, returned as a file URL, or empty for none
QString exportedIcon(const QString &appId, const QList<Installation> &installations);

Q_DECLARE_METATYPE(Package)
