// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import io.github.jedace07.depot

/// Details and actions for one installed package
FormCard.FormCardPage {
    id: page

    required property string packageKey

    property var pkg: Flatpak.packages.get(packageKey)
    property var info: ({})
    property bool infoLoading: false
    readonly property bool installed: pkg.key !== undefined
    readonly property var dependents: installed && pkg.isRuntime ? Flatpak.packages.dependentsOf(pkg.ref) : []
    readonly property string dataSizeText: {
        // Re-evaluated as sizes come in
        Flatpak.userData.calculating;
        const size = installed ? Flatpak.userData.sizeOf([pkg.dataPath]) : 0;
        return size > 0 ? Flatpak.formatSize(size) : (Flatpak.userData.calculating ? i18nc("@info:status", "Calculating…") : Flatpak.formatSize(0));
    }

    function refresh(): void {
        pkg = Flatpak.packages.get(packageKey);
        if (!installed) {
            return;
        }
        infoLoading = true;
        Flatpak.fetchInfo(packageKey, result => {
            page.info = result;
            page.infoLoading = false;
        });
    }

    function value(field: string): string {
        return info[field] !== undefined ? info[field] : "";
    }

    title: installed ? pkg.name : i18nc("@title:window", "Package")

    property bool wasInstalled: false

    Component.onCompleted: {
        refresh();
        wasInstalled = installed;
    }

    // Once the package is uninstalled there is nothing left to show
    onInstalledChanged: {
        if (installed) {
            wasInstalled = true;
        } else if (wasInstalled) {
            applicationWindow().closePage(page);
        }
    }

    Connections {
        target: Flatpak
        function onLoaded(): void {
            page.refresh();
        }
    }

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
            text: i18nc("@action:button", "Open")
            icon.name: "media-playback-start"
            visible: page.installed && !page.pkg.isRuntime
            onTriggered: {
                if (!Flatpak.run(page.packageKey)) {
                    applicationWindow().showPassiveNotification(i18nc("@info", "Could not open %1", page.pkg.name));
                }
            }
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Uninstall…")
            icon.name: "edit-delete"
            visible: page.installed
            onTriggered: {
                uninstallDialog.keys = [page.packageKey];
                uninstallDialog.open();
            }
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Copy Launch Command")
            icon.name: "edit-copy"
            visible: page.installed && !page.pkg.isRuntime
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: {
                Flatpak.copyToClipboard(Flatpak.launchCommand(page.packageKey));
                applicationWindow().showPassiveNotification(i18nc("@info", "Copied launch command"));
            }
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Copy Ref")
            icon.name: "edit-copy"
            visible: page.installed
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: {
                Flatpak.copyToClipboard(page.pkg.fullRef);
                applicationWindow().showPassiveNotification(i18nc("@info", "Copied ref"));
            }
        }
    ]

    Kirigami.PlaceholderMessage {
        visible: !page.installed
        icon.name: "package-x-generic"
        text: i18nc("@info:placeholder", "This package is no longer installed")
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.gridUnit * 4
    }

    // Header
    ColumnLayout {
        visible: page.installed
        spacing: Kirigami.Units.smallSpacing
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.gridUnit

        PackageIcon {
            iconSource: page.pkg.iconSource ?? ""
            isRuntime: page.pkg.isRuntime ?? false
            Layout.preferredWidth: Kirigami.Units.iconSizes.enormous
            Layout.preferredHeight: Kirigami.Units.iconSizes.enormous
            Layout.alignment: Qt.AlignHCenter
        }
        Kirigami.Heading {
            text: page.pkg.name ?? ""
            level: 1
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }
        QQC2.Label {
            visible: text.length > 0
            text: page.value("summary")
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }
        Kirigami.SelectableLabel {
            text: page.pkg.appId ?? ""
            color: Kirigami.Theme.disabledTextColor
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }
        // The facts people look for first, ahead of the full property list further down
        QQC2.Label {
            text: page.installed ? [page.pkg.version, page.pkg.branch, page.pkg.sizeText, page.pkg.origin, Flatpak.installationName(page.pkg.installation)].filter(part => part && part.length > 0).join(" · ") : ""
            color: Kirigami.Theme.disabledTextColor
            font: Kirigami.Theme.smallFont
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }
    }

    Kirigami.InlineMessage {
        visible: page.installed && page.pkg.isEol
        type: Kirigami.MessageType.Warning
        text: {
            if (!page.installed) {
                return "";
            }
            let message = page.pkg.eolReason.length > 0 ? i18nc("@info", "This package is end of life: %1", page.pkg.eolReason) : i18nc("@info", "This package is end of life and no longer receives updates.");
            if (page.pkg.eolRebase.length > 0) {
                message += " " + i18nc("@info", "It has been replaced by %1.", page.pkg.eolRebase);
            }
            return message;
        }
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 30
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Kirigami.Units.largeSpacing
    }

    // User data
    FormCard.FormHeader {
        visible: page.installed && !page.pkg.isRuntime
        title: i18nc("@title:group", "User Data")
    }
    FormCard.FormCard {
        visible: page.installed && !page.pkg.isRuntime

        FormCard.FormTextDelegate {
            text: page.pkg.hasData ? page.pkg.dataPath : i18nc("@info", "This app has no user data")
            description: page.pkg.hasData ? i18nc("@info", "Size: %1", page.dataSizeText) : ""
            icon.name: "folder-documents"
        }
        FormCard.FormDelegateSeparator {
            visible: page.pkg.hasData ?? false
        }
        FormCard.FormButtonDelegate {
            visible: page.pkg.hasData ?? false
            text: i18nc("@action:button", "Open Data Folder")
            icon.name: "folder-open"
            onClicked: Flatpak.openFolder(page.pkg.dataPath)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Snapshots")
            description: i18nc("@info", "Back up or restore this app's user data")
            icon.name: "document-save-all"
            onClicked: applicationWindow().pageStack.push(Qt.resolvedUrl("SnapshotListPage.qml"), {
                appId: page.pkg.appId,
                appName: page.pkg.name
            })
        }
        FormCard.FormDelegateSeparator {
            visible: page.pkg.hasData ?? false
        }
        FormCard.FormButtonDelegate {
            visible: page.pkg.hasData ?? false
            text: i18nc("@action:button", "Move User Data to Trash…")
            icon.name: "user-trash"
            onClicked: trashDataDialog.open()
        }
    }

    // Updates
    FormCard.FormHeader {
        visible: page.installed
        title: i18nc("@title:group", "Updates")
    }
    FormCard.FormCard {
        visible: page.installed

        FormCard.FormSwitchDelegate {
            text: i18nc("@option:check", "Disable updates")
            description: i18nc("@info", "Masks this package so it is neither updated nor installed automatically")
            checked: page.pkg.isMasked ?? false
            enabled: !TaskQueue.busy
            onToggled: Flatpak.setMasked(page.packageKey, checked)
        }
        FormCard.FormDelegateSeparator {
            visible: page.pkg.isRuntime ?? false
        }
        FormCard.FormSwitchDelegate {
            visible: page.pkg.isRuntime ?? false
            text: i18nc("@option:check", "Pin runtime")
            description: i18nc("@info", "Keeps this runtime from being removed when no app uses it")
            checked: page.pkg.isPinned ?? false
            enabled: !TaskQueue.busy
            onToggled: Flatpak.setPinned(page.packageKey, checked)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Change Version…")
            description: i18nc("@info", "Downgrade or upgrade to another commit from %1", page.pkg.origin ?? "")
            icon.name: "vcs-commit"
            enabled: (page.pkg.origin ?? "").length > 0
            onClicked: applicationWindow().pageStack.push(Qt.resolvedUrl("ChangeVersionPage.qml"), {
                packageKey: page.packageKey,
                currentCommit: page.value("commit")
            })
        }
    }

    // Runtime users
    FormCard.FormHeader {
        visible: page.dependents.length > 0
        title: i18ncp("@title:group", "Used by %1 App", "Used by %1 Apps", page.dependents.length)
    }
    FormCard.FormCard {
        visible: page.dependents.length > 0

        Repeater {
            model: page.dependents

            delegate: FormCard.FormButtonDelegate {
                required property var modelData
                text: modelData.name
                description: modelData.appId
                icon.source: modelData.iconSource.length > 0 ? modelData.iconSource : "application-x-executable"
                onClicked: applicationWindow().pageStack.push(Qt.resolvedUrl("PropertiesPage.qml"), { packageKey: modelData.key })
            }
        }
    }

    // Properties
    FormCard.FormHeader {
        visible: page.installed
        title: i18nc("@title:group", "Properties")
    }
    FormCard.FormCard {
        visible: page.installed

        Repeater {
            model: [
                { label: i18nc("@label package property", "Version"), value: page.pkg.version },
                { label: i18nc("@label package property", "Branch"), value: page.pkg.branch },
                { label: i18nc("@label package property", "Architecture"), value: page.pkg.arch },
                { label: i18nc("@label package property", "Installation"), value: Flatpak.installationName(page.pkg.installation ?? "") },
                { label: i18nc("@label package property", "Origin"), value: page.pkg.origin },
                { label: i18nc("@label package property", "Installed Size"), value: page.pkg.sizeText },
                { label: i18nc("@label package property", "License"), value: page.value("license") },
                { label: i18nc("@label package property", "Collection"), value: page.value("collection") },
                { label: i18nc("@label package property", "SDK"), value: page.value("sdk") },
                { label: i18nc("@label package property", "Commit"), value: page.value("commit") },
                { label: i18nc("@label package property", "Parent"), value: page.value("parent") },
                { label: i18nc("@label package property", "Subject"), value: page.value("subject") },
                { label: i18nc("@label package property", "Date"), value: page.value("date") },
                { label: i18nc("@label package property", "Ref"), value: page.pkg.fullRef }
            ].filter(entry => entry.value !== undefined && entry.value.length > 0)

            delegate: ColumnLayout {
                required property var modelData
                required property int index
                spacing: 0
                Layout.fillWidth: true

                FormCard.FormDelegateSeparator {
                    visible: index > 0
                }
                FormCard.FormTextDelegate {
                    text: modelData.label
                    description: modelData.value
                    descriptionItem.textFormat: Text.PlainText
                    descriptionItem.wrapMode: Text.WrapAnywhere
                    Layout.fillWidth: true

                    trailing: QQC2.ToolButton {
                        icon.name: "edit-copy"
                        display: QQC2.AbstractButton.IconOnly
                        text: i18nc("@action:button", "Copy")
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: {
                            Flatpak.copyToClipboard(modelData.value);
                            applicationWindow().showPassiveNotification(i18nc("@info", "Copied %1", modelData.label));
                        }
                    }
                }
            }
        }

        FormCard.FormDelegateSeparator {
            visible: !(page.pkg.isRuntime ?? true)
        }
        FormCard.FormButtonDelegate {
            visible: !(page.pkg.isRuntime ?? true) && (page.pkg.runtime ?? "").length > 0
            text: i18nc("@label package property", "Runtime")
            description: page.pkg.runtime ?? ""
            icon.name: "application-x-sharedlib"
            onClicked: {
                const runtime = Flatpak.packages.getRef(page.pkg.runtime, page.pkg.installation);
                if (runtime.key !== undefined) {
                    applicationWindow().pageStack.push(Qt.resolvedUrl("PropertiesPage.qml"), { packageKey: runtime.key });
                } else {
                    applicationWindow().showPassiveNotification(i18nc("@info", "%1 is not installed", page.pkg.runtime));
                }
            }
        }

        FormCard.FormTextDelegate {
            visible: page.infoLoading
            text: i18nc("@info:status", "Loading details…")
        }
    }

    UninstallDialog {
        id: uninstallDialog
    }

    Kirigami.PromptDialog {
        id: trashDataDialog

        title: i18nc("@title:dialog", "Move User Data to Trash?")
        subtitle: i18nc("@info", "%1 will lose its settings and saved files. You can restore them from the trash.", page.pkg.name ?? "")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Move to Trash")
            icon.name: "user-trash"
            onTriggered: {
                Flatpak.trashUserData([page.pkg.dataPath]);
                trashDataDialog.close();
            }
        }
    }
}
