// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "taskqueue.h"

#include <QHash>
#include <QString>
#include <QStringList>

/// Snapshots are zstd tarballs of an app's ~/.var/app folder, stored as
/// <root>/<app id>/<unix time>_<version>.tar.zst next to a JSON file holding their name.
/// This is the same layout Warehouse uses, so its snapshots are listed too.
namespace Snapshots
{
inline constexpr QLatin1StringView ArchiveSuffix(".tar.zst");

/// Where Depot writes new snapshots
QString root();
/// Where Warehouse keeps its snapshots, readable since Depot can access ~/.var/app
QString warehouseRoot();
/// The number of snapshots per app id, across both roots
QHash<QString, int> counts();
/// The snapshot archives in the folder of one app
QStringList archives(const QString &folder);

/// The name saved in the JSON file of a snapshot archive, if it has one
QString readName(const QString &archivePath);
bool writeName(const QString &archivePath, const QString &name);

/// Saves the user data of an app, which takes up `dataSize` bytes
Task createTask(const QString &appId, const QString &appName, const QString &version, const QString &name, qint64 dataSize);
/// Replaces the user data of an app with a snapshot, moving the current data to the trash
Task applyTask(const QString &appId, const QString &archive);
Task trashTask(const QStringList &archives);
}
