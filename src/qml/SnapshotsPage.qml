// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kitemmodels as KItemModels
import io.github.jedace07.depot

/// Apps whose user data can be snapshotted, or that have snapshots to restore
Kirigami.ScrollablePage {
    id: page

    property bool selectionMode: false
    property var selection: []
    /// The app whose snapshots are open beside the list
    property string openAppId

    function toggle(appId: string): void {
        const next = selection.slice();
        const index = next.indexOf(appId);
        if (index >= 0) {
            next.splice(index, 1);
        } else {
            next.push(appId);
        }
        selection = next;
    }

    function setSelectionMode(enabled: bool): void {
        selectionMode = enabled;
        selection = [];
    }

    title: i18nc("@title:window", "Snapshots")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Select")
            icon.name: "edit-select"
            checkable: true
            checked: page.selectionMode
            onToggled: page.setSelectionMode(checked)
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Open Snapshots Folder")
            icon.name: "folder-open"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: Flatpak.openFolder(Flatpak.snapshotsFolder)
        }
    ]

    header: QQC2.ToolBar {
        contentItem: Kirigami.SearchField {
            id: searchField
            placeholderText: i18nc("@info:placeholder", "Search apps…")
            onTextChanged: proxy.invalidateFilter()
        }
    }

    footer: QQC2.ToolBar {
        visible: page.selectionMode
        position: QQC2.ToolBar.Footer

        contentItem: RowLayout {
            QQC2.Label {
                text: i18ncp("@info:status", "%1 selected", "%1 selected", page.selection.length)
                Layout.fillWidth: true
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Create Snapshots…")
                icon.name: "document-save"
                enabled: page.selection.length > 0
                onClicked: {
                    newSnapshotDialog.appIds = page.selection;
                    newSnapshotDialog.open();
                }
            }
        }
    }

    ListView {
        id: listView

        currentIndex: -1

        model: KItemModels.KSortFilterProxyModel {
            id: proxy

            sourceModel: Flatpak.snapshotApps
            filterRowCallback: (row, parent) => {
                const search = searchField.text.toLowerCase();
                if (search.length === 0) {
                    return true;
                }
                const index = sourceModel.index(row, 0, parent);
                return sourceModel.data(index, SnapshotAppsModel.NameRole).toLowerCase().includes(search) || sourceModel.data(index, SnapshotAppsModel.AppIdRole).toLowerCase().includes(search);
            }
        }

        section.property: "installed"
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            width: ListView.view.width
            text: section === "true" ? i18nc("@title:group", "Installed Apps") : i18nc("@title:group", "Apps That Are Not Installed")
        }

        delegate: Delegates.RoundedItemDelegate {
            id: delegate

            required property string appId
            required property string name
            required property string iconSource
            required property bool installed
            required property bool hasData
            required property int snapshotCount

            readonly property bool selected: page.selection.indexOf(appId) >= 0

            width: ListView.view.width
            text: name
            highlighted: !page.selectionMode && appId === page.openAppId
            enabled: !page.selectionMode || hasData
            onClicked: {
                if (page.selectionMode) {
                    page.toggle(appId);
                    return;
                }
                const stack = applicationWindow().pageStack;
                if (appId === page.openAppId && stack.depth > 1) {
                    applicationWindow().closePage(stack.get(1));
                    return;
                }
                stack.pop(page);
                stack.push(Qt.resolvedUrl("SnapshotListPage.qml"), {
                    appId: appId,
                    appName: name
                });
                page.openAppId = appId;
            }

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                QQC2.CheckBox {
                    visible: page.selectionMode
                    enabled: delegate.hasData
                    checked: delegate.selected
                    onToggled: page.toggle(delegate.appId)
                }

                PackageIcon {
                    iconSource: delegate.iconSource
                    opacity: delegate.installed ? 1 : 0.6
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                }

                KD.TitleSubtitle {
                    title: delegate.name
                    subtitle: delegate.appId
                    selected: delegate.down
                    Layout.fillWidth: true
                }

                QQC2.Label {
                    text: delegate.snapshotCount > 0 ? i18ncp("@info", "%1 snapshot", "%1 snapshots", delegate.snapshotCount) : i18nc("@info", "No snapshots")
                    color: Kirigami.Theme.disabledTextColor
                    font: Kirigami.Theme.smallFont
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: Flatpak.everLoaded && listView.count === 0
            icon.name: "document-save-all"
            text: searchField.text.length > 0 ? i18nc("@info:placeholder", "No matching apps") : i18nc("@info:placeholder", "Nothing to snapshot")
            explanation: searchField.text.length > 0 ? "" : i18nc("@info", "Apps show up here once they have user data or snapshots.")
        }
    }

    Connections {
        target: applicationWindow().pageStack
        function onDepthChanged(): void {
            if (applicationWindow().pageStack.depth <= 1) {
                page.openAppId = "";
            }
        }
    }

    NewSnapshotDialog {
        id: newSnapshotDialog
        onAccepted: page.setSelectionMode(false)
    }
}
