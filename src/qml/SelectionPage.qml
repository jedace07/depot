// SPDX-License-Identifier: MPL-2.0

import QtQuick
import org.kde.kirigami as Kirigami

/// A page with a list whose rows can be picked, to act on several at once
Kirigami.ScrollablePage {
    property bool selectionMode: false
    /// What identifies each picked row, such as a package key or a path
    property list<string> selection

    function isSelected(item: string): bool {
        return selection.includes(item);
    }

    function toggle(item: string): void {
        selection = isSelected(item) ? selection.filter(other => other !== item) : [...selection, item];
    }

    function setSelectionMode(enabled: bool): void {
        selectionMode = enabled;
        selection = [];
    }
}
