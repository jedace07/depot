// SPDX-License-Identifier: MPL-2.0

import QtQuick
import org.kde.kirigami as Kirigami

/// An app's exported icon, or a generic one for runtimes and apps without an icon
Kirigami.Icon {
    property string iconSource
    property bool isRuntime: false

    source: iconSource.length > 0 ? iconSource : (isRuntime ? "application-x-sharedlib" : "application-x-executable")
    fallback: isRuntime ? "application-x-sharedlib" : "application-x-executable"
    implicitWidth: Kirigami.Units.iconSizes.medium
    implicitHeight: Kirigami.Units.iconSizes.medium
}
