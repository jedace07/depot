// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.jedace07.depot

/// The snapshots of one app
Kirigami.ScrollablePage {
    id: page

    required property string appId
    property string appName: appId

    readonly property string dataPath: Flatpak.dataPathFor(appId)
    property bool hasData: Flatpak.exists(dataPath)

    title: i18nc("@title:window snapshots of an app", "Snapshots of %1", appName)

    actions: [
        Kirigami.Action {
            // Side by side columns have no back button, so detail pages close themselves
            text: i18nc("@action:button close this page", "Close")
            icon.name: "window-close"
            displayHint: Kirigami.DisplayHint.IconOnly
            visible: applicationWindow().pageStack.wideMode
            onTriggered: applicationWindow().closePage(page)
        },
        Kirigami.Action {
            text: i18nc("@action:button", "New Snapshot…")
            icon.name: "document-save"
            enabled: page.hasData
            onTriggered: {
                newSnapshotDialog.appIds = [page.appId];
                newSnapshotDialog.open();
            }
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Open Data Folder")
            icon.name: "folder-open"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: page.hasData
            onTriggered: Flatpak.openFolder(page.dataPath)
        }
    ]

    SnapshotModel {
        id: snapshots
        appId: page.appId
    }

    Connections {
        target: Flatpak
        function onSnapshotsChanged(): void {
            snapshots.reload();
            page.hasData = Flatpak.exists(page.dataPath);
        }
        function onLoaded(): void {
            page.hasData = Flatpak.exists(page.dataPath);
        }
    }

    ListView {
        id: listView

        model: snapshots
        currentIndex: -1

        delegate: Delegates.RoundedItemDelegate {
            id: delegate

            required property string name
            required property string path
            required property date date
            required property string version
            required property string sizeText
            required property bool fromWarehouse

            width: ListView.view.width
            text: name
            onClicked: menu.popup()

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Kirigami.Icon {
                    source: "application-x-archive"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                }

                KD.TitleSubtitle {
                    title: delegate.name.length > 0 ? delegate.name : Qt.formatDateTime(delegate.date, Qt.locale().dateTimeFormat(Locale.ShortFormat))
                    subtitle: {
                        const parts = [];
                        if (delegate.name.length > 0) {
                            parts.push(Qt.formatDateTime(delegate.date, Qt.locale().dateTimeFormat(Locale.ShortFormat)));
                        }
                        if (delegate.version.length > 0 && delegate.version !== "unknown") {
                            parts.push(i18nc("@info app version", "Version %1", delegate.version));
                        }
                        parts.push(delegate.sizeText);
                        return parts.join(" · ");
                    }
                    selected: delegate.down
                    Layout.fillWidth: true
                }

                Kirigami.Chip {
                    visible: delegate.fromWarehouse
                    text: i18nc("@info snapshot made by the Warehouse app", "Warehouse")
                    closable: false
                    checkable: false
                }

                QQC2.Button {
                    text: i18nc("@action:button", "Apply…")
                    icon.name: "document-revert"
                    enabled: !TaskQueue.busy
                    onClicked: {
                        applyDialog.archive = delegate.path;
                        applyDialog.open();
                    }
                }
                QQC2.ToolButton {
                    icon.name: "overflow-menu"
                    text: i18nc("@action:button", "Snapshot Actions")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: menu.popup()
                }
            }

            QQC2.Menu {
                id: menu

                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Rename…")
                    icon.name: "edit-rename"
                    onTriggered: {
                        renameDialog.archive = delegate.path;
                        renameField.text = delegate.name;
                        renameDialog.open();
                    }
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Copy Path")
                    icon.name: "edit-copy"
                    onTriggered: Flatpak.copyToClipboard(delegate.path)
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Move to Trash")
                    icon.name: "user-trash"
                    onTriggered: Flatpak.trashSnapshots([delegate.path])
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: listView.count === 0
            icon.name: "document-save-all"
            text: i18nc("@info:placeholder", "No snapshots")
            explanation: page.hasData ? i18nc("@info", "A snapshot saves a copy of this app's user data that you can restore later.") : i18nc("@info", "This app has no user data to snapshot.")
            helpfulAction: page.hasData ? newAction : null

            Kirigami.Action {
                id: newAction
                text: i18nc("@action:button", "New Snapshot…")
                icon.name: "document-save"
                onTriggered: {
                    newSnapshotDialog.appIds = [page.appId];
                    newSnapshotDialog.open();
                }
            }
        }
    }

    NewSnapshotDialog {
        id: newSnapshotDialog
    }

    Kirigami.PromptDialog {
        id: applyDialog

        property string archive

        title: i18nc("@title:dialog", "Apply Snapshot?")
        subtitle: i18nc("@info", "The current user data of %1 will be moved to the trash and replaced with this snapshot. Close the app before continuing.", page.appName)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Apply")
            icon.name: "document-revert"
            onTriggered: {
                Flatpak.applySnapshot(page.appId, applyDialog.archive);
                applyDialog.close();
            }
        }
    }

    Kirigami.Dialog {
        id: renameDialog

        property string archive

        title: i18nc("@title:dialog", "Rename Snapshot")
        padding: Kirigami.Units.largeSpacing
        preferredWidth: Kirigami.Units.gridUnit * 20
        standardButtons: Kirigami.Dialog.Cancel
        onOpened: renameField.forceActiveFocus()

        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Rename")
            icon.name: "edit-rename"
            onTriggered: {
                if (!snapshots.rename(renameDialog.archive, renameField.text.trim())) {
                    applicationWindow().showPassiveNotification(i18nc("@info", "Could not rename the snapshot"));
                }
                renameDialog.close();
            }
        }

        QQC2.TextField {
            id: renameField
            placeholderText: i18nc("@info:placeholder", "Snapshot name")
        }
    }
}
