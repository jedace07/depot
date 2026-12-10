// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

Kirigami.ScrollablePage {
    id: page

    property bool selectionMode: false
    property var selection: []
    /// The package whose details are open beside the list
    property string openKey

    function openDetails(key: string): void {
        // Clicking the open package again closes its details
        if (key === openKey && applicationWindow().pageStack.depth > 1) {
            applicationWindow().closePage(applicationWindow().pageStack.get(1));
            return;
        }
        applicationWindow().showPackage(key, page);
        openKey = key;
    }

    function toggle(key: string): void {
        const next = selection.slice();
        const index = next.indexOf(key);
        if (index >= 0) {
            next.splice(index, 1);
        } else {
            next.push(key);
        }
        selection = next;
    }

    function setSelectionMode(enabled: bool): void {
        selectionMode = enabled;
        selection = [];
    }

    title: i18nc("@title:window", "Packages")

    Kirigami.ColumnView.preventStealing: true

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Filter")
            icon.name: "view-filter"
            checkable: false
            checked: filterModel.filtered

            Kirigami.Action {
                text: i18nc("@option:check", "Apps")
                checkable: true
                checked: filterModel.showApps
                onTriggered: filterModel.showApps = checked
            }
            Kirigami.Action {
                text: i18nc("@option:check", "Runtimes")
                checkable: true
                checked: filterModel.showRuntimes
                onTriggered: filterModel.showRuntimes = checked
            }
            Kirigami.Action {
                separator: true
            }
            Kirigami.Action {
                text: i18nc("@option:check", "End of Life Only")
                checkable: true
                checked: filterModel.eolOnly
                onTriggered: filterModel.eolOnly = checked
            }
            Kirigami.Action {
                text: i18nc("@option:check", "Masked or Pinned Only")
                checkable: true
                checked: filterModel.maskedOnly
                onTriggered: filterModel.maskedOnly = checked
            }
            Kirigami.Action {
                separator: true
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "More Filters…")
                icon.name: "configure"
                onTriggered: filtersDialog.open()
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Reset Filters")
                icon.name: "edit-clear-all"
                enabled: filterModel.filtered
                onTriggered: filterModel.resetFilters()
            }
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Sort")
            icon.name: "view-sort"

            Kirigami.Action {
                text: i18nc("@option:radio sort packages", "By Name")
                checkable: true
                checked: filterModel.sortMode === PackageFilterModel.SortByName
                onTriggered: filterModel.sortMode = PackageFilterModel.SortByName
            }
            Kirigami.Action {
                text: i18nc("@option:radio sort packages", "By ID")
                checkable: true
                checked: filterModel.sortMode === PackageFilterModel.SortById
                onTriggered: filterModel.sortMode = PackageFilterModel.SortById
            }
            Kirigami.Action {
                text: i18nc("@option:radio sort packages", "By Size")
                checkable: true
                checked: filterModel.sortMode === PackageFilterModel.SortBySize
                onTriggered: filterModel.sortMode = PackageFilterModel.SortBySize
            }
        },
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
            shortcut: StandardKey.Refresh
            onTriggered: Flatpak.reload(true)
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Remove Unused Runtimes…")
            icon.name: "edit-clear"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: unusedDialog.open()
        }
    ]

    header: QQC2.ToolBar {
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            Kirigami.SearchField {
                id: searchField

                placeholderText: i18nc("@info:placeholder", "Search packages…")
                onTextChanged: filterModel.searchText = text
                Layout.fillWidth: true

                Shortcut {
                    sequences: [StandardKey.Find]
                    onActivated: searchField.forceActiveFocus()
                }
            }

            Flow {
                visible: filterModel.filtered
                spacing: Kirigami.Units.smallSpacing
                Layout.fillWidth: true

                Kirigami.Chip {
                    visible: !filterModel.showApps || !filterModel.showRuntimes
                    text: filterModel.showApps ? i18nc("@info filter chip", "Runtimes hidden") : i18nc("@info filter chip", "Apps hidden")
                    checkable: false
                    onRemoved: {
                        filterModel.showApps = true;
                        filterModel.showRuntimes = true;
                    }
                }
                Kirigami.Chip {
                    visible: filterModel.installation.length > 0
                    text: i18nc("@info filter chip", "Installation: %1", Flatpak.installationName(filterModel.installation))
                    checkable: false
                    onRemoved: filterModel.installation = ""
                }
                Kirigami.Chip {
                    visible: filterModel.remote.length > 0
                    text: i18nc("@info filter chip", "Remote: %1", filterModel.remote)
                    checkable: false
                    onRemoved: filterModel.remote = ""
                }
                Kirigami.Chip {
                    visible: filterModel.runtime.length > 0
                    text: i18nc("@info filter chip", "Runtime: %1", filterModel.runtime)
                    checkable: false
                    onRemoved: filterModel.runtime = ""
                }
                Kirigami.Chip {
                    visible: filterModel.eolOnly
                    text: i18nc("@info filter chip", "End of life")
                    checkable: false
                    onRemoved: filterModel.eolOnly = false
                }
                Kirigami.Chip {
                    visible: filterModel.maskedOnly
                    text: i18nc("@info filter chip", "Masked or pinned")
                    checkable: false
                    onRemoved: filterModel.maskedOnly = false
                }
            }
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
                text: i18nc("@action:button", "Select All")
                icon.name: "edit-select-all"
                onClicked: page.selection = filterModel.allKeys()
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Copy IDs")
                icon.name: "edit-copy"
                enabled: page.selection.length > 0
                onClicked: {
                    const ids = page.selection.map(key => Flatpak.packages.get(key).appId);
                    Flatpak.copyToClipboard(ids.join("\n"));
                    applicationWindow().showPassiveNotification(i18nc("@info", "Copied IDs"));
                }
            }
            QQC2.ToolButton {
                text: i18nc("@action:button", "Uninstall…")
                icon.name: "edit-delete"
                enabled: page.selection.length > 0
                onClicked: {
                    uninstallDialog.keys = page.selection;
                    uninstallDialog.open();
                }
            }
        }
    }

    ListView {
        id: listView

        currentIndex: -1
        reuseItems: true

        model: PackageFilterModel {
            id: filterModel
            sourceModel: Flatpak.packages
        }

        section.property: filterModel.sortMode === PackageFilterModel.SortBySize || !filterModel.showApps || !filterModel.showRuntimes ? "" : "isRuntime"
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            width: ListView.view.width
            text: section === "true" ? i18nc("@title:group", "Runtimes") : i18nc("@title:group", "Apps")
        }

        delegate: PackageDelegate {
            width: ListView.view.width
            selectionMode: page.selectionMode
            selected: page.selection.indexOf(key) >= 0
            highlighted: !page.selectionMode && key === page.openKey
            onToggleSelected: page.toggle(key)
            onContextMenuRequested: {
                contextMenu.packageKey = key;
                contextMenu.isRuntime = isRuntime;
                contextMenu.appId = appId;
                contextMenu.popup();
            }
            onClicked: {
                if (page.selectionMode) {
                    page.toggle(key);
                    return;
                }
                page.openDetails(key);
            }
        }

        Kirigami.LoadingPlaceholder {
            anchors.centerIn: parent
            visible: Flatpak.loading && !Flatpak.everLoaded
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: Flatpak.everLoaded && listView.count === 0
            icon.name: searchField.text.length > 0 || filterModel.filtered ? "edit-none" : "package-x-generic"
            text: searchField.text.length > 0 || filterModel.filtered ? i18nc("@info:placeholder", "No matching packages") : i18nc("@info:placeholder", "No packages installed")
            helpfulAction: filterModel.filtered ? resetAction : null

            Kirigami.Action {
                id: resetAction
                text: i18nc("@action:button", "Reset Filters")
                icon.name: "edit-clear-all"
                onTriggered: filterModel.resetFilters()
            }
        }
    }

    Connections {
        target: applicationWindow().pageStack
        function onDepthChanged(): void {
            if (applicationWindow().pageStack.depth <= 1) {
                page.openKey = "";
            }
        }
    }

    Connections {
        target: Flatpak
        function onLoaded(): void {
            // Drop selections of packages that are gone
            page.selection = page.selection.filter(key => Object.keys(Flatpak.packages.get(key)).length > 0);
        }
    }

    QQC2.Menu {
        id: contextMenu

        property string packageKey
        property string appId
        property bool isRuntime

        QQC2.MenuItem {
            visible: !contextMenu.isRuntime
            height: visible ? implicitHeight : 0
            text: i18nc("@action:inmenu", "Open")
            icon.name: "media-playback-start"
            onTriggered: Flatpak.run(contextMenu.packageKey)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Show Details")
            icon.name: "documentinfo"
            onTriggered: page.openDetails(contextMenu.packageKey)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Copy ID")
            icon.name: "edit-copy"
            onTriggered: Flatpak.copyToClipboard(contextMenu.appId)
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Uninstall…")
            icon.name: "edit-delete"
            onTriggered: {
                uninstallDialog.keys = [contextMenu.packageKey];
                uninstallDialog.open();
            }
        }
    }

    UninstallDialog {
        id: uninstallDialog
        onAccepted: page.setSelectionMode(false)
    }

    Kirigami.PromptDialog {
        id: unusedDialog

        title: i18nc("@title:dialog", "Remove Unused Runtimes?")
        subtitle: i18nc("@info", "Runtimes and extensions that no installed app needs anymore will be uninstalled from every installation.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Remove")
            icon.name: "edit-delete"
            onTriggered: {
                Flatpak.uninstallUnused();
                unusedDialog.close();
            }
        }
    }

    Kirigami.Dialog {
        id: filtersDialog

        title: i18nc("@title:dialog", "Filter Packages")
        padding: Kirigami.Units.largeSpacing
        preferredWidth: Kirigami.Units.gridUnit * 24
        standardButtons: Kirigami.Dialog.Close

        Kirigami.FormLayout {
            QQC2.ComboBox {
                id: installationCombo

                Kirigami.FormData.label: i18nc("@label:listbox", "Installation:")
                textRole: "name"
                valueRole: "id"
                model: [{ id: "", name: i18nc("@item:inlistbox no filter", "Any") }].concat(Flatpak.installations)
                currentIndex: Math.max(0, indexOfValue(filterModel.installation))
                onActivated: filterModel.installation = currentValue
            }
            QQC2.ComboBox {
                Kirigami.FormData.label: i18nc("@label:listbox", "Remote:")
                model: [i18nc("@item:inlistbox no filter", "Any")].concat(Flatpak.remotes.count >= 0 ? Flatpak.remotes.names() : [])
                currentIndex: Math.max(0, model.indexOf(filterModel.remote))
                onActivated: filterModel.remote = currentIndex === 0 ? "" : currentText
            }
            QQC2.ComboBox {
                Kirigami.FormData.label: i18nc("@label:listbox", "Runtime:")
                model: [i18nc("@item:inlistbox no filter", "Any")].concat(Flatpak.usedRuntimes)
                currentIndex: Math.max(0, model.indexOf(filterModel.runtime))
                onActivated: filterModel.runtime = currentIndex === 0 ? "" : currentText
                Layout.maximumWidth: Kirigami.Units.gridUnit * 16
            }
        }
    }

    /// Lets other pages filter this list, e.g. to show the apps using a runtime
    function filterByRuntime(runtime: string): void {
        filterModel.resetFilters();
        filterModel.runtime = runtime;
    }

    function filterByRemote(remote: string): void {
        filterModel.resetFilters();
        filterModel.remote = remote;
    }
}
