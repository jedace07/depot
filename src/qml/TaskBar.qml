// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

/// Shows the progress of the running task at the bottom of the window
QQC2.ToolBar {
    id: bar

    visible: TaskQueue.busy
    // Kirigami drawers subtract the footer height even while it is hidden
    height: visible ? implicitHeight : 0
    position: QQC2.ToolBar.Footer

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.BusyIndicator {
            running: bar.visible
            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
        }

        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Layout.fillWidth: true

            RowLayout {
                Layout.fillWidth: true

                QQC2.Label {
                    text: TaskQueue.cancelling ? i18nc("@info:status", "Cancelling…") : TaskQueue.title
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                QQC2.Label {
                    visible: TaskQueue.queued > 0
                    text: i18ncp("@info:status", "%1 more queued", "%1 more queued", TaskQueue.queued)
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            QQC2.ProgressBar {
                from: 0
                to: 1
                value: Math.max(0, TaskQueue.progress)
                indeterminate: TaskQueue.progress < 0
                Layout.fillWidth: true
            }

            QQC2.Label {
                visible: text.length > 0
                text: TaskQueue.detail
                color: Kirigami.Theme.disabledTextColor
                font: Kirigami.Theme.smallFont
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        QQC2.Button {
            text: i18nc("@action:button", "Cancel")
            icon.name: "dialog-cancel"
            enabled: !TaskQueue.cancelling
            onClicked: TaskQueue.cancel()
        }
    }
}
