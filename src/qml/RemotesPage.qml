// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kitemmodels as KItemModels
import io.github.jedace07.depot

/// The remotes of every installation
Kirigami.ScrollablePage {
    id: page

    property bool showDisabled: true

    title: i18nc("@title:window", "Remotes")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Add Remote…")
            icon.name: "list-add"
            onTriggered: addDialog.open()
        },
        Kirigami.Action {
            text: i18nc("@option:check", "Show Disabled")
            icon.name: "view-hidden"
            checkable: true
            checked: page.showDisabled
            onToggled: page.showDisabled = checked
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Refresh")
            icon.name: "view-refresh"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: !Flatpak.loading
            onTriggered: Flatpak.reload(true)
        }
    ]

    ListView {
        id: listView

        currentIndex: -1

        model: KItemModels.KSortFilterProxyModel {
            id: proxy
            sourceModel: Flatpak.remotes
            filterRowCallback: (row, parent) => page.showDisabled || !sourceModel.data(sourceModel.index(row, 0, parent), RemoteModel.DisabledRole)
        }

        section.property: "installation"
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            width: ListView.view.width
            text: Flatpak.installationName(section)
        }

        delegate: Delegates.RoundedItemDelegate {
            id: delegate

            required property string name
            required property string title
            required property string url
            required property string installation
            required property string comment
            required property bool disabled
            required property bool noGpgVerify
            required property int packages

            width: ListView.view.width
            text: title
            onClicked: menu.popup()

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Kirigami.Icon {
                    source: "network-server-database"
                    opacity: delegate.disabled ? 0.5 : 1
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                }

                KD.TitleSubtitle {
                    title: delegate.title === delegate.name ? delegate.title : i18nc("@info remote title, then its name", "%1 (%2)", delegate.title, delegate.name)
                    subtitle: delegate.comment.length > 0 ? delegate.comment : delegate.url
                    selected: delegate.down
                    opacity: delegate.disabled ? 0.6 : 1
                    Layout.fillWidth: true
                }

                Kirigami.Chip {
                    visible: delegate.disabled
                    text: i18nc("@info remote state", "Disabled")
                    closable: false
                    checkable: false
                }

                Kirigami.Icon {
                    visible: delegate.noGpgVerify
                    source: "security-low"
                    implicitWidth: Kirigami.Units.iconSizes.small
                    implicitHeight: Kirigami.Units.iconSizes.small
                    QQC2.ToolTip.text: i18nc("@info:tooltip", "Signatures are not verified for this remote")
                    QQC2.ToolTip.visible: gpgHover.hovered
                    HoverHandler {
                        id: gpgHover
                    }
                }

                QQC2.Label {
                    text: i18ncp("@info installed packages from a remote", "%1 package", "%1 packages", delegate.packages)
                    color: Kirigami.Theme.disabledTextColor
                    font: Kirigami.Theme.smallFont
                }

                QQC2.ToolButton {
                    icon.name: "overflow-menu"
                    text: i18nc("@action:button", "Remote Actions")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: menu.popup()
                }
            }

            QQC2.Menu {
                id: menu

                QQC2.MenuItem {
                    text: delegate.disabled ? i18nc("@action:inmenu", "Enable") : i18nc("@action:inmenu", "Disable")
                    icon.name: delegate.disabled ? "checkmark" : "dialog-cancel"
                    onTriggered: Flatpak.setRemoteEnabled(delegate.installation, delegate.name, delegate.disabled)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Show Installed Packages")
                    icon.name: "view-list-details"
                    enabled: delegate.packages > 0
                    onTriggered: applicationWindow().showPackagesFrom(delegate.name)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Copy Name")
                    icon.name: "edit-copy"
                    onTriggered: Flatpak.copyToClipboard(delegate.name)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Copy URL")
                    icon.name: "edit-copy"
                    enabled: delegate.url.length > 0
                    onTriggered: Flatpak.copyToClipboard(delegate.url)
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Remove…")
                    icon.name: "edit-delete"
                    onTriggered: {
                        removeDialog.remote = delegate.name;
                        removeDialog.installation = delegate.installation;
                        removeDialog.packages = delegate.packages;
                        removeDialog.open();
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: Flatpak.everLoaded && listView.count === 0
            icon.name: "network-server-database"
            text: i18nc("@info:placeholder", "No remotes")
            explanation: i18nc("@info", "Add a remote such as Flathub to install apps from it.")
            helpfulAction: Kirigami.Action {
                text: i18nc("@action:button", "Add Remote…")
                icon.name: "list-add"
                onTriggered: addDialog.open()
            }
        }
    }

    onShowDisabledChanged: proxy.invalidateFilter()

    AddRemoteDialog {
        id: addDialog
    }

    Kirigami.PromptDialog {
        id: removeDialog

        property string remote
        property string installation
        property int packages

        title: i18nc("@title:dialog", "Remove %1?", remote)
        subtitle: packages > 0 ? i18ncp("@info", "%1 installed package comes from this remote and will no longer get updates.", "%1 installed packages come from this remote and will no longer get updates.", packages) : i18nc("@info", "You can add it back later.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Remove")
            icon.name: "edit-delete"
            onTriggered: {
                Flatpak.removeRemote(removeDialog.installation, removeDialog.remote);
                removeDialog.close();
            }
        }
    }
}
