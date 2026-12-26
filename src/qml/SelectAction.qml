// SPDX-License-Identifier: MPL-2.0

import org.kde.kirigami as Kirigami

/// Starts and ends picking rows on a page
Kirigami.Action {
    required property SelectionPage target

    text: i18nc("@action:button", "Select")
    icon.name: "edit-select"
    checkable: true
    checked: target.selectionMode
    onToggled: target.setSelectionMode(checked)
}
