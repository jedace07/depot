// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.jedace07.depot

/// Adds a well known remote, or a custom one from a URL or .flatpakrepo file
Kirigami.Dialog {
    id: dialog

    readonly property bool nameValid: /^[A-Za-z0-9][A-Za-z0-9._-]*$/.test(nameField.text)
    readonly property bool nameTaken: Flatpak.remotes.contains(installationCombo.installation, nameField.text)
    readonly property bool locationValid: locationField.text.trim().length > 0

    /// Well known remotes to pick from
    readonly property var popularRemotes: [
        {
            name: "flathub",
            title: "Flathub",
            url: "https://dl.flathub.org/repo/flathub.flatpakrepo",
            description: i18nc("@info", "Central repository of Flatpak applications")
        },
        {
            name: "flathub-beta",
            title: "Flathub Beta",
            url: "https://flathub.org/beta-repo/flathub-beta.flatpakrepo",
            description: i18nc("@info", "Beta builds of Flatpak applications")
        },
        {
            name: "flatpark",
            title: "FlatPark",
            url: "https://dl.flatpark.org/flatpark.flatpakrepo",
            description: i18nc("@info", "Yet another Flatpak hub — AI-assisted welcome")
        },
        {
            name: "appcenter",
            title: "AppCenter",
            url: "https://flatpak.elementary.io/repo.flatpakrepo",
            description: i18nc("@info", "The open source, pay-what-you-want app store from elementary")
        },
        {
            name: "gnome-nightly",
            title: "GNOME Nightly",
            url: "https://nightly.gnome.org/gnome-nightly.flatpakrepo",
            description: i18nc("@info", "The latest beta GNOME apps and runtimes")
        },
        {
            name: "webkit-sdk",
            title: "WebKit Developer SDK",
            url: "https://software.igalia.com/flatpak-refs/webkit-sdk.flatpakrepo",
            description: i18nc("@info", "Central repository of the WebKit Developer and Runtime SDK")
        }
    ]

    function fill(name: string, title: string, location: string): void {
        nameField.text = name;
        titleField.text = title;
        locationField.text = location;
    }

    title: i18nc("@title:dialog", "Add Remote")
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 28
    standardButtons: Kirigami.Dialog.Cancel

    onOpened: {
        fill("", "", "");
        tabBar.currentIndex = 0;
    }

    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Add")
        icon.name: "list-add"
        enabled: dialog.nameValid && !dialog.nameTaken && dialog.locationValid
        onTriggered: {
            Flatpak.addRemote(installationCombo.installation, nameField.text, titleField.text.trim(), locationField.text.trim());
            dialog.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.TabBar {
            id: tabBar
            Layout.fillWidth: true

            QQC2.TabButton {
                text: i18nc("@title:tab", "Popular")
            }
            QQC2.TabButton {
                text: i18nc("@title:tab", "Custom")
            }
        }

        // Popular remotes, picking one fills in the custom form
        ColumnLayout {
            visible: tabBar.currentIndex === 0
            spacing: 0
            Layout.fillWidth: true

            Repeater {
                model: dialog.popularRemotes

                delegate: Delegates.RoundedItemDelegate {
                    id: popular

                    required property var modelData
                    readonly property bool added: Flatpak.remotes.count >= 0 && Flatpak.remotes.contains(installationCombo.installation, modelData.name)

                    text: modelData.title
                    enabled: !added
                    Layout.fillWidth: true
                    onClicked: {
                        dialog.fill(modelData.name, modelData.title, modelData.url);
                        tabBar.currentIndex = 1;
                    }

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing

                        KD.TitleSubtitle {
                            title: popular.modelData.title
                            subtitle: popular.added ? i18nc("@info", "Already added") : popular.modelData.description
                            selected: popular.down
                            Layout.fillWidth: true
                        }
                        Kirigami.Icon {
                            source: popular.added ? "checkmark" : "go-next"
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: Kirigami.Units.iconSizes.small
                        }
                    }
                }
            }
        }

        Kirigami.FormLayout {
            visible: tabBar.currentIndex === 1
            Layout.fillWidth: true

            QQC2.TextField {
                id: titleField
                Kirigami.FormData.label: i18nc("@label:textbox", "Title:")
                placeholderText: i18nc("@info:placeholder", "Optional")
            }
            QQC2.TextField {
                id: nameField
                Kirigami.FormData.label: i18nc("@label:textbox", "Name:")
                placeholderText: i18nc("@info:placeholder", "e.g. flathub")
            }
            RowLayout {
                Kirigami.FormData.label: i18nc("@label:textbox", "URL or file:")

                QQC2.TextField {
                    id: locationField
                    placeholderText: "https://…/repo.flatpakrepo"
                    Layout.fillWidth: true
                }
                QQC2.Button {
                    icon.name: "document-open"
                    text: i18nc("@action:button", "Browse…")
                    display: QQC2.AbstractButton.IconOnly
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    onClicked: repoFileDialog.open()
                }
            }
            InstallationComboBox {
                id: installationCombo
                Kirigami.FormData.label: i18nc("@label:listbox", "Installation:")
            }
        }

        Kirigami.InlineMessage {
            visible: tabBar.currentIndex === 1 && nameField.text.length > 0 && (!dialog.nameValid || dialog.nameTaken)
            type: Kirigami.MessageType.Error
            text: dialog.nameTaken ? i18nc("@info", "This installation already has a remote with this name.") : i18nc("@info", "Names may only contain letters, numbers, dots, dashes and underscores.")
            Layout.fillWidth: true
        }
    }

    FileDialog {
        id: repoFileDialog
        title: i18nc("@title:window", "Choose a Repository File")
        nameFilters: [i18nc("@item:inlistbox file filter", "Flatpak repositories (*.flatpakrepo)")]
        onAccepted: {
            locationField.text = selectedFile.toString();
            if (nameField.text.length === 0) {
                nameField.text = Flatpak.remoteNameFor(selectedFile);
            }
        }
    }
}
