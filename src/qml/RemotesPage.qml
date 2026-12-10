// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.jedace07.depot

/// The remotes of every installation
Kirigami.ScrollablePage {
    id: page

    title: i18nc("@title:window", "Remotes")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Add Remote…")
            icon.name: "list-add"
            onTriggered: addDialog.open()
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

        model: Flatpak.remotes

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
            // Clicking shows what the remote provides; the switch and menu hold everything else
            onClicked: {
                if (packages > 0) {
                    applicationWindow().showPackagesFrom(name);
                }
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: menu.popup()
            }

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
                    subtitle: {
                        const parts = [];
                        if (delegate.noGpgVerify) {
                            parts.push(i18nc("@info remote without GPG verification", "Signatures not verified"));
                        }
                        parts.push(delegate.comment.length > 0 ? delegate.comment : delegate.url);
                        return parts.filter(part => part.length > 0).join(" · ");
                    }
                    selected: delegate.down
                    opacity: delegate.disabled ? 0.6 : 1
                    Layout.fillWidth: true
                }

                QQC2.Label {
                    text: i18ncp("@info installed packages from a remote", "%1 package", "%1 packages", delegate.packages)
                    color: Kirigami.Theme.disabledTextColor
                    font: Kirigami.Theme.smallFont
                }

                // Flipped right away; the reload after the task brings the real state back if it fails
                QQC2.Switch {
                    checked: !delegate.disabled
                    onToggled: Flatpak.setRemoteEnabled(delegate.installation, delegate.name, checked)

                    Accessible.name: checked ? i18nc("@action:button", "Disable %1", delegate.title) : i18nc("@action:button", "Enable %1", delegate.title)
                    QQC2.ToolTip.text: checked ? i18nc("@info:tooltip", "Enabled") : i18nc("@info:tooltip", "Disabled")
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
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
