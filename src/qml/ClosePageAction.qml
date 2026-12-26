// SPDX-License-Identifier: MPL-2.0

import QtQuick
import org.kde.kirigami as Kirigami

/// Closes a page shown beside another one. Side by side columns have no back button, so detail pages
/// close themselves
Kirigami.Action {
    required property Item target

    text: i18nc("@action:button close this page", "Close")
    icon.name: "window-close"
    displayHint: Kirigami.DisplayHint.IconOnly
    visible: applicationWindow().pageStack.wideMode
    onTriggered: applicationWindow().closePage(target)
}
