// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kitemmodels as KItemModels
import io.github.jedace07.depot

/// The data folders apps keep in ~/.var/app, split by whether the app is still installed
Kirigami.ScrollablePage {
    id: page

    readonly property bool showLeftovers: tabBar.currentIndex === 1
    property bool selectionMode: false
    property var selection: []

    function toggle(path: string): void {
        const next = selection.slice();
        const index = next.indexOf(path);
        if (index >= 0) {
            next.splice(index, 1);
        } else {
            next.push(path);
        }
        selection = next;
    }

    function setSelectionMode(enabled: bool): void {
        selectionMode = enabled;
        selection = [];
    }

    function allPaths(): var {
        const paths = [];
        for (let row = 0; row < proxy.rowCount(); ++row) {
            paths.push(proxy.data(proxy.index(row, 0), UserDataModel.PathRole));
        }
        return paths;
    }

    title: i18nc("@title:window", "User Data")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Select")
            icon.name: "edit-select"
            checkable: true
            checked: page.selectionMode
            onToggled: page.setSelectionMode(checked)
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Refresh")
            icon.name: "view-refresh"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: !Flatpak.loading
            onTriggered: Flatpak.reload(true)
        }
    ]

    header: QQC2.ToolBar {
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.TabBar {
                id: tabBar
                Layout.fillWidth: true
                onCurrentIndexChanged: page.setSelectionMode(false)

                QQC2.TabButton {
                    // Totals only show once every folder is measured, rather than visibly counting up
                    text: Flatpak.userData.calculating ? i18nc("@title:tab user data of installed apps", "Installed Apps") : i18nc("@title:tab user data of installed apps, then total size", "Installed Apps (%1)", Flatpak.userData.formatSize(Flatpak.userData.activeSize))
                }
                QQC2.TabButton {
                    text: Flatpak.userData.calculating ? i18nc("@title:tab user data of uninstalled apps", "Leftovers") : i18nc("@title:tab user data of uninstalled apps, then total size", "Leftovers (%1)", Flatpak.userData.formatSize(Flatpak.userData.leftoverSize))
                }
            }

            Kirigami.SearchField {
                id: searchField
                placeholderText: i18nc("@info:placeholder", "Search user data…")
                onTextChanged: proxy.invalidateFilter()
                Layout.fillWidth: true
            }
        }
    }

    footer: QQC2.ToolBar {
        visible: page.selectionMode
        position: QQC2.ToolBar.Footer

        contentItem: RowLayout {
            QQC2.Label {
                text: i18ncp("@info:status selected folders and their size", "%1 selected (%2)", "%1 selected (%2)", page.selection.length, Flatpak.userData.formatSize(Flatpak.userData.sizeOf(page.selection)))
                Layout.fillWidth: true
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Select All")
                icon.name: "edit-select-all"
                onClicked: page.selection = page.allPaths()
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Copy Paths")
                icon.name: "edit-copy"
                enabled: page.selection.length > 0
                onClicked: {
                    Flatpak.copyToClipboard(page.selection.join("\n"));
                    applicationWindow().showPassiveNotification(i18nc("@info", "Copied paths"));
                }
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Move to Trash…")
                icon.name: "user-trash"
                enabled: page.selection.length > 0
                onClicked: {
                    trashDialog.paths = page.selection;
                    trashDialog.open();
                }
            }
        }
    }

    ListView {
        id: listView

        currentIndex: -1

        model: KItemModels.KSortFilterProxyModel {
            id: proxy

            sourceModel: Flatpak.userData
            filterRowCallback: (row, parent) => {
                const index = sourceModel.index(row, 0, parent);
                if (sourceModel.data(index, UserDataModel.InstalledRole) === page.showLeftovers) {
                    return false;
                }
                const search = searchField.text.toLowerCase();
                return search.length === 0 || sourceModel.data(index, UserDataModel.NameRole).toLowerCase().includes(search) || sourceModel.data(index, UserDataModel.AppIdRole).toLowerCase().includes(search);
            }
        }

        delegate: Delegates.RoundedItemDelegate {
            id: delegate

            required property string appId
            required property string name
            required property string iconSource
            required property string path
            required property string sizeText
            required property bool installed

            readonly property bool selected: page.selection.indexOf(path) >= 0

            width: ListView.view.width
            text: name
            onClicked: page.selectionMode ? page.toggle(path) : Flatpak.openFolder(path)

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                QQC2.CheckBox {
                    visible: page.selectionMode
                    checked: delegate.selected
                    onToggled: page.toggle(delegate.path)
                }

                PackageIcon {
                    iconSource: delegate.iconSource
                    opacity: delegate.installed ? 1 : 0.6
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                }

                KD.TitleSubtitle {
                    title: delegate.name
                    subtitle: delegate.name === delegate.appId ? delegate.path : delegate.appId
                    selected: delegate.down
                    Layout.fillWidth: true
                }

                QQC2.Label {
                    text: delegate.sizeText.length > 0 ? delegate.sizeText : "…"
                    color: Kirigami.Theme.disabledTextColor
                }

                QQC2.ToolButton {
                    visible: !page.selectionMode
                    icon.name: "folder-open"
                    text: i18nc("@action:button", "Open Folder")
                    display: QQC2.AbstractButton.IconOnly
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Flatpak.openFolder(delegate.path)
                }
                QQC2.ToolButton {
                    visible: !page.selectionMode
                    icon.name: "user-trash"
                    text: i18nc("@action:button", "Move to Trash")
                    display: QQC2.AbstractButton.IconOnly
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: {
                        trashDialog.paths = [delegate.path];
                        trashDialog.open();
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: Flatpak.everLoaded && listView.count === 0
            icon.name: page.showLeftovers ? "checkmark" : "folder-documents"
            text: searchField.text.length > 0 ? i18nc("@info:placeholder", "No matching user data") : page.showLeftovers ? i18nc("@info:placeholder", "No leftover data") : i18nc("@info:placeholder", "No user data")
            explanation: searchField.text.length === 0 && page.showLeftovers ? i18nc("@info", "Every data folder belongs to an installed app.") : ""
        }
    }

    onShowLeftoversChanged: proxy.invalidateFilter()

    Kirigami.PromptDialog {
        id: trashDialog

        property var paths: []

        title: i18ncp("@title:dialog", "Move %1 Folder to Trash?", "Move %1 Folders to Trash?", paths.length)
        subtitle: i18nc("@info", "Apps lose the settings and files kept here. You can restore them from the trash.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Move to Trash")
            icon.name: "user-trash"
            onTriggered: {
                Flatpak.trashUserData(trashDialog.paths);
                trashDialog.close();
                page.setSelectionMode(false);
            }
        }
    }
}
