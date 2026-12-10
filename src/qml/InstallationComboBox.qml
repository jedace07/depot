// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import io.github.jedace07.depot

/// Picks one of the Flatpak installations, defaulting to the system one
QQC2.ComboBox {
    id: combo

    readonly property string installation: currentValue ?? "system"

    function select(id: string): void {
        const index = indexOfValue(id);
        if (index >= 0) {
            currentIndex = index;
        }
    }

    model: Flatpak.installations
    textRole: "name"
    valueRole: "id"

    Component.onCompleted: select("system")
}
