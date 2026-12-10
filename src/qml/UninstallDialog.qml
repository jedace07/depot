// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

/// Confirms uninstalling one or more packages, optionally trashing their user data
Kirigami.Dialog {
    id: dialog

    property var keys: []

    readonly property var packages: keys.map(key => Flatpak.packages.get(key)).filter(p => p.key !== undefined)
    readonly property var withData: packages.filter(p => !p.isRuntime && p.hasData)

    title: packages.length === 1 ? i18nc("@title:dialog", "Uninstall %1?", packages[0].name) : i18ncp("@title:dialog", "Uninstall %1 Package?", "Uninstall %1 Packages?", packages.length)
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.Cancel

    onOpened: trashCheck.checked = false

    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Uninstall")
        icon.name: "edit-delete"
        onTriggered: {
            Flatpak.uninstall(dialog.keys, trashCheck.checked);
            dialog.accept();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            text: dialog.packages.length === 1 ? i18nc("@info", "%1 will be removed from the %2 installation.", dialog.packages[0].appId, Flatpak.installationName(dialog.packages[0].installation)) : dialog.packages.map(p => p.name).join(", ")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        QQC2.CheckBox {
            id: trashCheck

            visible: dialog.withData.length > 0
            text: i18nc("@option:check", "Move user data to the trash")
            Layout.fillWidth: true
        }

        QQC2.Label {
            visible: trashCheck.visible
            text: i18nc("@info", "Settings and files the app saved in its data folder. Leave this unchecked to keep them for a reinstall.")
            color: Kirigami.Theme.disabledTextColor
            font: Kirigami.Theme.smallFont
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
}
