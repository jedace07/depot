// SPDX-License-Identifier: MPL-2.0

import QtQuick
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

Kirigami.ApplicationWindow {
    id: root

    /// Files passed on the command line
    property list<url> filesToOpen

    title: i18nc("@title:window", "Depot")
    width: Kirigami.Units.gridUnit * 62
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 22
    minimumHeight: Kirigami.Units.gridUnit * 20

    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.ShowBackButton
    pageStack.defaultColumnWidth: Kirigami.Units.gridUnit * 21

    /// Shows the details of a package, from any page
    function showPackage(key: string, fromPage: var): void {
        if (fromPage) {
            pageStack.pop(fromPage);
        }
        pageStack.push(Qt.resolvedUrl("PropertiesPage.qml"), { packageKey: key });
    }

    /// Removes a page pushed beside a list, along with any pages after it
    function closePage(page: var): void {
        const index = page.Kirigami.ColumnView.index;
        if (index > 0) {
            pageStack.pop(pageStack.get(index - 1));
        }
    }

    /// Switches to the packages page, showing only packages from one remote
    function showPackagesFrom(remote: string): void {
        packagesAction.trigger();
        const packagesPage = pagePool.pageForUrl(Qt.resolvedUrl("PackagesPage.qml"));
        if (packagesPage) {
            packagesPage.filterByRemote(remote);
        }
    }

    function showError(title: string, details: string): void {
        errorDialog.title = title;
        errorDialog.details = details;
        errorDialog.open();
    }

    /// Offers to install the files from the command line, one after another
    function openNextFile(): void {
        if (filesToOpen.length > 0) {
            const next = filesToOpen[0];
            filesToOpen = filesToOpen.slice(1);
            openFile(next);
        }
    }

    function openFile(url: url): void {
        installFileDialog.file = url;
        installFileDialog.open();
    }

    /// Whether the sidebar fits beside a page. Kirigami's wideScreen counts the sidebar's own width,
    /// which changes with this, so basing the sidebar on wideScreen makes a binding loop
    readonly property bool sidebarFits: width >= pageStack.defaultColumnWidth + Kirigami.Units.gridUnit * 12

    Kirigami.PagePool {
        id: pagePool
    }

    globalDrawer: Kirigami.GlobalDrawer {
        id: drawer

        isMenu: false
        modal: !root.sidebarFits
        collapsible: true
        showHeaderWhenCollapsed: true
        width: collapsed ? implicitWidth : Kirigami.Units.gridUnit * 12

        // Becoming modal, the drawer closes and stops being collapsible, and Kirigami undoes neither
        // when there is room again, so the sidebar would stay hidden after the window was narrow once
        onModalChanged: {
            if (!modal) {
                collapsible = true;
                drawerOpen = true;
            }
        }

        header: Kirigami.AbstractApplicationHeader {
            contentItem: Kirigami.Heading {
                visible: !drawer.collapsed
                text: i18nc("@title application name", "Depot")
                level: 2
                leftPadding: Kirigami.Units.largeSpacing
                elide: Text.ElideRight
            }
        }

        actions: [
            Kirigami.PagePoolAction {
                id: packagesAction
                text: i18nc("@action:button sidebar page", "Packages")
                icon.name: "package-x-generic"
                pagePool: pagePool
                page: Qt.resolvedUrl("PackagesPage.qml")
            },
            Kirigami.PagePoolAction {
                text: i18nc("@action:button sidebar page", "Remotes")
                icon.name: "network-server-database"
                pagePool: pagePool
                page: Qt.resolvedUrl("RemotesPage.qml")
            },
            Kirigami.PagePoolAction {
                text: i18nc("@action:button sidebar page", "User Data")
                icon.name: "folder-documents"
                pagePool: pagePool
                page: Qt.resolvedUrl("UserDataPage.qml")
            },
            Kirigami.PagePoolAction {
                text: i18nc("@action:button sidebar page", "Snapshots")
                icon.name: "document-save-all"
                pagePool: pagePool
                page: Qt.resolvedUrl("SnapshotsPage.qml")
            },
            Kirigami.PagePoolAction {
                text: i18nc("@action:button sidebar page", "Install")
                icon.name: "download"
                pagePool: pagePool
                page: Qt.resolvedUrl("InstallPage.qml")
            },
            Kirigami.Action {
                separator: true
            },
            // A regular page rather than a layer, since the other actions only switch the stack under any layer
            Kirigami.PagePoolAction {
                text: i18nc("@action:button sidebar page", "About Depot")
                icon.name: "help-about"
                pagePool: pagePool
                page: Qt.resolvedUrl("AboutPage.qml")
            }
        ]
    }

    Component.onCompleted: {
        packagesAction.trigger();
        openNextFile();
    }

    footer: TaskBar {}

    Connections {
        target: TaskQueue

        function onTaskFinished(title: string, success: bool, cancelled: bool, message: string): void {
            if (success) {
                root.showPassiveNotification(message);
            } else if (cancelled) {
                root.showPassiveNotification(i18nc("@info", "Cancelled: %1", title));
            } else {
                root.showError(i18nc("@title:window failed task, e.g. Uninstalling Foo failed", "%1 failed", title), message);
            }
        }
    }

    Connections {
        target: Flatpak

        function onLoadingChanged(): void {
            if (!Flatpak.loading && Flatpak.loadError.length > 0) {
                root.showError(i18nc("@title:window", "Could not load packages"), Flatpak.loadError);
            }
        }
    }

    ErrorDialog {
        id: errorDialog
    }

    InstallFileDialog {
        id: installFileDialog
        onClosed: root.openNextFile()
    }
}
