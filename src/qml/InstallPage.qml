// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.jedace07.depot

/// Searches the remotes of an installation and installs the picked apps
Kirigami.ScrollablePage {
    id: page

    /// Picked packages, as objects with appId, branch, name, remote and installation
    property var pending: []

    function pendingIndex(appId: string, branch: string, remote: string, installation: string): int {
        return pending.findIndex(p => p.appId === appId && p.branch === branch && p.remote === remote && p.installation === installation);
    }

    function togglePending(entry: var): void {
        const next = pending.slice();
        const index = pendingIndex(entry.appId, entry.branch, entry.remote, entry.installation);
        if (index >= 0) {
            next.splice(index, 1);
        } else {
            next.push(entry);
        }
        pending = next;
    }

    function installPending(): void {
        const groups = {};
        for (const p of pending) {
            const group = p.installation + "\n" + p.remote;
            if (groups[group] === undefined) {
                groups[group] = { installation: p.installation, remote: p.remote, refs: [] };
            }
            groups[group].refs.push(p.appId + "//" + p.branch);
        }
        for (const group of Object.values(groups)) {
            Flatpak.install(group.installation, group.remote, group.refs);
        }
        pending = [];
    }

    title: i18nc("@title:window", "Install")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Install from File…")
            icon.name: "document-import"
            onTriggered: fileDialog.open()
        }
    ]

    header: QQC2.ToolBar {
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Layout.fillWidth: true

                QQC2.Label {
                    text: i18nc("@label:listbox installation to install into", "Install to:")
                }
                InstallationComboBox {
                    id: installationCombo
                    onActivated: search.clear()
                    Layout.fillWidth: true
                }
                QQC2.Label {
                    text: i18nc("@label:listbox remote to install from", "From:")
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                }
                QQC2.ComboBox {
                    id: remoteCombo

                    textRole: "title"
                    valueRole: "name"
                    model: [{ name: "", title: i18nc("@item:inlistbox", "All Remotes") }].concat(Flatpak.remotes.count >= 0 ? Flatpak.remotes.enabledRemotes(installationCombo.installation) : [])
                    onActivated: {
                        if (searchField.text.length > 0) {
                            search.search(searchField.text);
                        }
                    }
                    Layout.fillWidth: true
                }
            }

            Kirigami.SearchField {
                id: searchField

                placeholderText: i18nc("@info:placeholder", "Search for apps to install…")
                autoAccept: false
                onAccepted: search.search(text)
                Layout.fillWidth: true
            }
        }
    }

    footer: QQC2.ToolBar {
        visible: page.pending.length > 0
        position: QQC2.ToolBar.Footer

        contentItem: RowLayout {
            QQC2.Label {
                text: i18ncp("@info:status", "%1 package picked", "%1 packages picked", page.pending.length)
                Layout.fillWidth: true
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Review")
                icon.name: "view-list-details"
                onClicked: reviewMenu.popup()

                QQC2.Menu {
                    id: reviewMenu

                    Repeater {
                        model: page.pending
                        delegate: QQC2.MenuItem {
                            required property var modelData
                            text: i18nc("@action:inmenu remove picked app: name, branch, remote", "Remove %1 (%2, %3)", modelData.name, modelData.branch, modelData.remote)
                            icon.name: "list-remove"
                            onTriggered: page.togglePending(modelData)
                        }
                    }
                }
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Clear")
                icon.name: "edit-clear"
                onClicked: page.pending = []
            }
            QQC2.Button {
                text: i18nc("@action:button", "Install")
                icon.name: "download"
                highlighted: true
                onClicked: page.installPending()
            }
        }
    }

    ListView {
        id: listView

        currentIndex: -1

        model: SearchModel {
            id: search
            installation: installationCombo.installation
            remote: remoteCombo.currentValue ?? ""
        }

        delegate: Delegates.RoundedItemDelegate {
            id: delegate

            required property string name
            required property string description
            required property string appId
            required property string version
            required property string branch
            required property var remotes
            required property bool installed

            readonly property string remote: remotes.length > 0 ? remotes[0] : ""
            readonly property bool picked: page.pendingIndex(appId, branch, remote, installationCombo.installation) >= 0

            function toggle(): void {
                page.togglePending({
                    appId: appId,
                    branch: branch,
                    name: name,
                    remote: remote,
                    installation: installationCombo.installation
                });
            }

            width: ListView.view.width
            text: name
            enabled: !installed
            onClicked: toggle()

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                QQC2.CheckBox {
                    checked: delegate.picked || delegate.installed
                    enabled: !delegate.installed
                    onToggled: delegate.toggle()
                }

                KD.TitleSubtitle {
                    title: delegate.name
                    subtitle: delegate.description.length > 0 ? delegate.description : delegate.appId
                    selected: delegate.down
                    Layout.fillWidth: true
                }

                QQC2.Label {
                    text: [delegate.installed ? i18nc("@info", "Installed") : delegate.version, delegate.branch, delegate.remotes.join(", ")].filter(s => s.length > 0).join(" · ")
                    color: Kirigami.Theme.disabledTextColor
                    font: Kirigami.Theme.smallFont
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 12
                }
            }
        }

        Kirigami.LoadingPlaceholder {
            anchors.centerIn: parent
            visible: search.status === SearchModel.Searching
            text: i18nc("@info:status", "Searching…")
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: search.status !== SearchModel.Searching && listView.count === 0
            icon.name: search.status === SearchModel.Failed ? "data-error" : search.status === SearchModel.Done ? "edit-none" : "search"
            text: {
                switch (search.status) {
                case SearchModel.Failed:
                    return i18nc("@info:placeholder", "Could not search");
                case SearchModel.Done:
                    return i18nc("@info:placeholder", "No results");
                default:
                    return i18nc("@info:placeholder", "Search for apps");
                }
            }
            explanation: {
                switch (search.status) {
                case SearchModel.Failed:
                    return search.errorString;
                case SearchModel.Done:
                    return i18nc("@info", "Try another search, or check that the remote is enabled.");
                default:
                    return i18nc("@info", "Find apps in the remotes of the %1 installation, pick the ones you want, then install them together.", Flatpak.installationName(installationCombo.installation));
                }
            }
            helpfulAction: search.status === SearchModel.Idle ? fileAction : null

            Kirigami.Action {
                id: fileAction
                text: i18nc("@action:button", "Install from File…")
                icon.name: "document-import"
                onTriggered: fileDialog.open()
            }
        }
    }

    Kirigami.InlineMessage {
        parent: listView
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            margins: Kirigami.Units.largeSpacing
        }
        visible: search.truncated
        type: Kirigami.MessageType.Information
        text: i18nc("@info", "Only the first 200 results are shown. Search for something more specific to find the rest.")
    }

    Connections {
        target: Flatpak
        function onLoaded(): void {
            search.refreshInstalled();
        }
    }

    FileDialog {
        id: fileDialog
        title: i18nc("@title:window", "Install from File")
        nameFilters: [
            i18nc("@item:inlistbox file filter", "Flatpak files (*.flatpak *.flatpakref *.flatpakrepo)"),
            i18nc("@item:inlistbox file filter", "Flatpak bundles (*.flatpak)"),
            i18nc("@item:inlistbox file filter", "Flatpak references (*.flatpakref)"),
            i18nc("@item:inlistbox file filter", "Flatpak repositories (*.flatpakrepo)")
        ]
        onAccepted: applicationWindow().openFile(selectedFile)
    }
}
