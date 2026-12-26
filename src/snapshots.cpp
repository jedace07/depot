// SPDX-License-Identifier: MPL-2.0

#include "snapshots.h"

#include "host.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <atomic>
#include <memory>

namespace Snapshots
{
namespace
{
/// Snapshots compress to roughly this fraction of the data, used to estimate progress
constexpr double CompressionRatio = 2.2;

QString infoPath(const QString &archivePath)
{
    return archivePath.chopped(ArchiveSuffix.size()) + QStringLiteral(".json");
}
}

QString root()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/snapshots");
}

QString warehouseRoot()
{
    return Host::userDataPath(QStringLiteral("io.github.flattool.Warehouse")) + QStringLiteral("/data/Snapshots");
}

QStringList archives(const QString &folder)
{
    return QDir(folder).entryList({QLatin1Char('*') + ArchiveSuffix}, QDir::Files, QDir::Name);
}

QHash<QString, int> counts()
{
    QHash<QString, int> result;
    for (const QString &base : {root(), warehouseRoot()}) {
        const QDir dir(base);
        for (const QString &appId : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const auto found = int(archives(dir.filePath(appId)).size());
            if (found > 0) {
                result[appId] += found;
            }
        }
    }
    return result;
}

QString readName(const QString &archivePath)
{
    QFile file(infoPath(archivePath));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("name")).toString();
}

bool writeName(const QString &archivePath, const QString &name)
{
    QFile file(infoPath(archivePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const QJsonObject info{
        {QStringLiteral("snapshot_version"), 1},
        {QStringLiteral("name"), name},
    };
    return file.write(QJsonDocument(info).toJson()) > 0;
}

Task createTask(const QString &appId, const QString &appName, const QString &version, const QString &name, qint64 dataSize)
{
    const QString folder = root() + QLatin1Char('/') + appId;
    QString fileVersion = version.isEmpty() ? QStringLiteral("unknown") : version;
    fileVersion.replace(QLatin1Char('/'), QLatin1Char('-'));
    const QString archive = QStringLiteral("%1/%2_%3").arg(folder, QString::number(QDateTime::currentSecsSinceEpoch()), fileVersion) + ArchiveSuffix;

    return {
        .title = i18nc("@info:status", "Creating a snapshot of %1", appName),
        .doneMessage = i18nc("@info", "Created a snapshot of %1", appName),
        .steps =
            {
                {.work =
                     [folder] {
                         return QDir().mkpath(folder) ? QString() : i18nc("@info", "Could not create the folder %1", folder);
                     }},
                {
                    .label = i18nc("@info:status", "Compressing"),
                    .command = {QStringLiteral("tar"),
                                QStringLiteral("--zstd"),
                                QStringLiteral("-cf"),
                                archive,
                                QStringLiteral("-C"),
                                Host::userDataPath(appId),
                                QStringLiteral(".")},
                    .onHost = false,
                    .progress = TaskStep::Progress::Path,
                    .progressPath = archive,
                    .expectedSize = qint64(double(dataSize) / CompressionRatio),
                },
                {.work =
                     [archive, name] {
                         return writeName(archive, name) ? QString() : i18nc("@info", "Could not save the snapshot name");
                     }},
            },
        .cleanup =
            [archive] {
                QFile::remove(archive);
                QFile::remove(infoPath(archive));
            },
        .reloadAfter = false,
    };
}

Task applyTask(const QString &appId, const QString &archive)
{
    const QString dataPath = Host::userDataPath(appId);
    auto extracting = std::make_shared<std::atomic_bool>(false);

    return {
        .title = i18nc("@info:status", "Applying a snapshot of %1", appId),
        .doneMessage = i18nc("@info", "Applied a snapshot of %1", appId),
        .steps =
            {
                {
                    .label = i18nc("@info:status", "Moving current user data to the trash"),
                    .work =
                        [dataPath, extracting] {
                            const QString error = Host::trash({dataPath});
                            if (!error.isEmpty()) {
                                return error;
                            }
                            if (!QDir().mkpath(dataPath)) {
                                return i18nc("@info", "Could not create the folder %1", dataPath);
                            }
                            extracting->store(true);
                            return QString();
                        },
                },
                {
                    .label = i18nc("@info:status", "Extracting"),
                    .command = {QStringLiteral("tar"), QStringLiteral("--zstd"), QStringLiteral("-xf"), archive, QStringLiteral("-C"), dataPath},
                    .onHost = false,
                    .progress = TaskStep::Progress::Path,
                    .progressPath = dataPath,
                    .expectedSize = qint64(double(QFileInfo(archive).size()) * CompressionRatio),
                },
            },
        // The previous data is already in the trash, so only a half extracted snapshot is removed
        .cleanup =
            [dataPath, extracting] {
                if (extracting->load()) {
                    QDir(dataPath).removeRecursively();
                }
            },
    };
}

Task trashTask(const QStringList &archives)
{
    QStringList paths;
    for (const QString &archive : archives) {
        paths << archive << infoPath(archive);
    }
    return {
        .title = i18ncp("@info:status", "Trashing %1 snapshot", "Trashing %1 snapshots", archives.size()),
        .doneMessage = i18ncp("@info", "Moved %1 snapshot to the trash", "Moved %1 snapshots to the trash", archives.size()),
        .steps = {{.work =
                       [paths] {
                           return Host::trash(paths);
                       }}},
        .reloadAfter = false,
    };
}
}
