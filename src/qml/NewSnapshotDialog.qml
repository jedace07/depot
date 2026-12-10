// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

/// Names and creates snapshots of one or more apps' user data
Kirigami.Dialog {
    id: dialog

    property var appIds: []

    title: appIds.length === 1 ? i18nc("@title:dialog", "New Snapshot") : i18ncp("@title:dialog", "New Snapshot of %1 App", "New Snapshots of %1 Apps", appIds.length)
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 22
    standardButtons: Kirigami.Dialog.Cancel

    onOpened: {
        nameField.text = "";
        nameField.forceActiveFocus();
    }

    customFooterActions: Kirigami.Action {
        id: createAction
        text: i18nc("@action:button", "Create")
        icon.name: "document-save"
        onTriggered: {
            Flatpak.createSnapshots(dialog.appIds, nameField.text.trim());
            dialog.accept();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.TextField {
            id: nameField
            placeholderText: i18nc("@info:placeholder", "Name (optional)")
            onAccepted: createAction.trigger()
            Layout.fillWidth: true
        }

        QQC2.Label {
            text: i18nc("@info", "Close the apps first, so their data is not changing while it is saved.")
            color: Kirigami.Theme.disabledTextColor
            font: Kirigami.Theme.smallFont
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
}
