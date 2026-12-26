// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jedace07.depot

/// Installs a .flatpak bundle or .flatpakref, or adds the remote of a .flatpakrepo
Kirigami.Dialog {
    id: dialog

    property url file
    readonly property int kind: Flatpak.fileKind(file)
    readonly property string remoteName: Flatpak.remoteNameFor(file)

    title: kind === Flatpak.RepoFile ? i18nc("@title:dialog", "Add Remote") : i18nc("@title:dialog", "Install from File")
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.Cancel

    customFooterActions: Kirigami.Action {
        text: dialog.kind === Flatpak.RepoFile ? i18nc("@action:button", "Add Remote") : i18nc("@action:button", "Install")
        icon.name: dialog.kind === Flatpak.RepoFile ? "list-add" : "download"
        enabled: dialog.kind !== Flatpak.UnknownFile && (dialog.kind !== Flatpak.RepoFile || dialog.remoteName.length > 0)
        onTriggered: {
            if (dialog.kind === Flatpak.RepoFile) {
                Flatpak.addRemote(installationCombo.installation, dialog.remoteName, "", dialog.file.toString());
            } else {
                Flatpak.installFile(dialog.file, installationCombo.installation);
            }
            dialog.close();
        }
    }

    Kirigami.FormLayout {
        QQC2.Label {
            Kirigami.FormData.label: i18nc("@label", "File:")
            text: Flatpak.fileName(dialog.file)
            elide: Text.ElideMiddle
            Layout.maximumWidth: Kirigami.Units.gridUnit * 14
        }
        QQC2.Label {
            Kirigami.FormData.label: i18nc("@label", "Type:")
            text: {
                switch (dialog.kind) {
                case Flatpak.BundleFile:
                    return i18nc("@info file type", "Flatpak bundle");
                case Flatpak.RefFile:
                    return i18nc("@info file type", "Flatpak reference");
                case Flatpak.RepoFile:
                    return i18nc("@info file type", "Flatpak repository, added as remote “%1”", dialog.remoteName);
                default:
                    return i18nc("@info file type", "Not a Flatpak file");
                }
            }
            wrapMode: Text.Wrap
            Layout.maximumWidth: Kirigami.Units.gridUnit * 14
        }
        InstallationComboBox {
            id: installationCombo
            Kirigami.FormData.label: i18nc("@label:listbox", "Installation:")
        }
    }
}
