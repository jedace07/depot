// SPDX-License-Identifier: MPL-2.0

#include "depot-version.h"
#include "flatpakbackend.h"

#include <KAboutData>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QUrl>

int main(int argc, char *argv[])
{
    KIconTheme::initTheme();
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("depot");

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KAboutData about(QStringLiteral("depot"),
                     i18nc("@title application name", "Depot"),
                     QStringLiteral(DEPOT_VERSION_STRING),
                     i18nc("@info application summary", "Manage installed Flatpaks, remotes, user data and snapshots"),
                     KAboutLicense::Custom,
                     i18nc("@info", "© 2026 Depot contributors"));
    about.setLicenseText(QStringLiteral("Mozilla Public License 2.0"));
    about.setDesktopFileName(QStringLiteral(DEPOT_APP_ID));
    about.setOrganizationDomain("jedace07.github.io");
    about.setHomepage(QStringLiteral("https://github.com/jedace07/depot"));
    about.setBugAddress("https://github.com/jedace07/depot/issues");
    about.addAuthor(QStringLiteral("jedace07"), i18nc("@info:credit", "Developer"), {}, QStringLiteral("https://github.com/jedace07"));
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral(DEPOT_APP_ID)));

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    parser.addPositionalArgument(QStringLiteral("files"), i18nc("@info:shell", "Flatpak bundles, refs or repo files to install"), QStringLiteral("[files…]"));
    parser.process(app);
    about.processCommandLine(&parser);

    QList<QUrl> files;
    for (const QString &argument : parser.positionalArguments()) {
        files << QUrl::fromUserInput(argument, QDir::currentPath(), QUrl::AssumeLocalFile);
    }
    if (!files.isEmpty()) {
        FlatpakBackend::instance()->addPendingFiles(files);
    }

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.loadFromModule("io.github.jedace07.depot", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    return app.exec();
}
