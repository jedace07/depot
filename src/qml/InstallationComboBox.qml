// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import io.github.jedace07.depot

/// Picks one of the Flatpak installations, defaulting to the system one
QQC2.ComboBox {
    id: combo

    readonly property string installation: currentValue ?? "system"
    /// Set once the user picks an installation, so loading the list no longer moves the selection
    property bool chosen: false

    function select(id: string): void {
        const index = indexOfValue(id);
        if (index >= 0) {
            currentIndex = index;
        }
    }

    model: Flatpak.installations
    textRole: "name"
    valueRole: "id"

    // The list is often still empty when the combo box is created, as it loads in the background,
    // and the combo box then falls back to the first entry, User. It does so after count changes,
    // so selecting has to wait
    onCountChanged: Qt.callLater(() => {
        if (!chosen) {
            select("system");
        }
    })
    Component.onCompleted: select("system")

    Connections {
        target: combo
        function onActivated(): void {
            combo.chosen = true;
        }
    }
}
