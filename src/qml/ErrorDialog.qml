// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

/// Shows an error with its full output, which can be copied for bug reports
Kirigami.Dialog {
    id: dialog

    property string details

    width: Math.min(Kirigami.Units.gridUnit * 34, QQC2.Overlay.overlay ? QQC2.Overlay.overlay.width - Kirigami.Units.gridUnit * 2 : Kirigami.Units.gridUnit * 34)
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    customFooterActions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Copy Details")
            icon.name: "edit-copy"
            onTriggered: {
                Flatpak.copyToClipboard(dialog.details);
                dialog.close();
            }
        }
    ]

    QQC2.ScrollView {
        implicitHeight: Math.min(detailsArea.implicitHeight, Kirigami.Units.gridUnit * 16)

        QQC2.TextArea {
            id: detailsArea

            text: dialog.details
            readOnly: true
            wrapMode: TextEdit.Wrap
            font.family: "monospace"
        }
    }
}
