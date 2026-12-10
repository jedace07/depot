// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.jedace07.depot

/// A row in the packages list
Delegates.RoundedItemDelegate {
    id: delegate

    required property int index
    required property string name
    required property string appId
    required property string branch
    required property string arch
    required property string installation
    required property string key
    required property string iconSource
    required property string sizeText
    required property bool isRuntime
    required property bool isEol
    required property bool isMasked
    required property bool isPinned

    property bool selectionMode: false
    property bool selected: false

    signal toggleSelected()
    signal contextMenuRequested()

    text: name

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: delegate.contextMenuRequested()
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.CheckBox {
            visible: delegate.selectionMode
            checked: delegate.selected
            onToggled: delegate.toggleSelected()
            Accessible.name: i18nc("@action:checkbox", "Select %1", delegate.name)
        }

        PackageIcon {
            iconSource: delegate.iconSource
            isRuntime: delegate.isRuntime
            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
        }

        KD.TitleSubtitle {
            title: delegate.name
            subtitle: delegate.appId
            selected: delegate.highlighted || delegate.down
            Layout.fillWidth: true
        }

        Kirigami.Icon {
            visible: delegate.isEol
            source: "data-warning"
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: Kirigami.Units.iconSizes.small

            QQC2.ToolTip.text: i18nc("@info:tooltip", "End of life")
            QQC2.ToolTip.visible: eolHover.hovered
            HoverHandler {
                id: eolHover
            }
        }

        Kirigami.Icon {
            visible: delegate.isMasked || delegate.isPinned
            source: delegate.isPinned ? "pin" : "lock"
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: Kirigami.Units.iconSizes.small

            QQC2.ToolTip.text: delegate.isPinned ? i18nc("@info:tooltip", "Pinned") : i18nc("@info:tooltip", "Updates disabled")
            QQC2.ToolTip.visible: lockHover.hovered
            HoverHandler {
                id: lockHover
            }
        }

        // Nearly every app is on "stable", so only other branches are worth pointing out
        QQC2.Label {
            visible: delegate.isRuntime || delegate.branch !== "stable"
            text: delegate.branch
            color: Kirigami.Theme.disabledTextColor
            font: Kirigami.Theme.smallFont
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignRight
            Layout.maximumWidth: Kirigami.Units.gridUnit * 5
        }

        QQC2.Label {
            visible: Flatpak.packages.installationsInUse.length > 1
            text: Flatpak.installationName(delegate.installation)
            color: Kirigami.Theme.disabledTextColor
            font: Kirigami.Theme.smallFont
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
        }
    }
}
