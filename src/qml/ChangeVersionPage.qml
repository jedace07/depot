// SPDX-License-Identifier: MPL-2.0

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.jedace07.depot

/// Lists the commit history of a package's ref, to switch to an older or newer commit
Kirigami.ScrollablePage {
    id: page

    required property string packageKey
    property string currentCommit

    readonly property var pkg: Flatpak.packages.get(packageKey)
    property var commits: []
    property string error
    property bool loading: true
    property string selectedCommit

    title: i18nc("@title:window", "Change Version")

    Component.onCompleted: {
        Flatpak.fetchCommits(packageKey, result => {
            page.loading = false;
            if (result.error !== undefined) {
                page.error = result.error;
                return;
            }
            page.commits = result.commits;
        });
    }

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Apply")
            icon.name: "dialog-ok-apply"
            enabled: page.selectedCommit.length > 0 && page.selectedCommit !== page.currentCommit
            onTriggered: confirmDialog.open()
        },
        Kirigami.Action {
            // Side by side columns have no back button, so detail pages close themselves
            text: i18nc("@action:button close this page", "Close")
            icon.name: "window-close"
            displayHint: Kirigami.DisplayHint.IconOnly
            visible: applicationWindow().pageStack.wideMode
            onTriggered: applicationWindow().closePage(page)
        }
    ]

    header: QQC2.Control {
        padding: Kirigami.Units.largeSpacing
        visible: !page.loading && page.error.length === 0

        contentItem: QQC2.Label {
            text: i18nc("@info", "Pick the commit of %1 to switch to. Downloading an older commit can bring back old bugs, so consider disabling updates to keep it.", page.pkg.name ?? "")
            wrapMode: Text.Wrap
        }
    }

    ListView {
        id: listView

        model: page.commits
        currentIndex: -1

        delegate: Delegates.RoundedItemDelegate {
            id: delegate

            required property var modelData
            required property int index

            readonly property bool isCurrent: modelData.commit === page.currentCommit

            width: ListView.view.width
            highlighted: page.selectedCommit === modelData.commit
            text: modelData.subject ?? modelData.commit
            onClicked: page.selectedCommit = modelData.commit

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                QQC2.RadioButton {
                    checked: delegate.highlighted
                    onToggled: page.selectedCommit = delegate.modelData.commit
                }

                KD.TitleSubtitle {
                    title: delegate.modelData.subject ?? i18nc("@info", "No description")
                    subtitle: (delegate.modelData.date ?? "") + " · " + delegate.modelData.commit.substring(0, 12)
                    selected: delegate.highlighted
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Kirigami.Chip {
                    visible: delegate.isCurrent
                    text: i18nc("@info the installed commit", "Installed")
                    closable: false
                    checkable: false
                }
            }
        }

        Kirigami.LoadingPlaceholder {
            anchors.centerIn: parent
            visible: page.loading
            text: i18nc("@info:status", "Loading history from %1…", page.pkg.origin ?? "")
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: page.error.length > 0
            icon.name: "data-error"
            text: i18nc("@info:placeholder", "Could not load the history")
            explanation: page.error
        }
    }

    Kirigami.Dialog {
        id: confirmDialog

        title: i18nc("@title:dialog", "Change Version?")
        padding: Kirigami.Units.largeSpacing
        preferredWidth: Kirigami.Units.gridUnit * 22
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Change Version")
            icon.name: "dialog-ok-apply"
            onTriggered: {
                Flatpak.changeVersion(page.packageKey, page.selectedCommit, maskCheck.checked);
                confirmDialog.close();
                applicationWindow().pageStack.pop();
            }
        }

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label {
                text: i18nc("@info", "%1 will be switched to commit %2.", page.pkg.name ?? "", page.selectedCommit.substring(0, 12))
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            QQC2.CheckBox {
                id: maskCheck
                text: i18nc("@option:check", "Disable updates afterwards")
                checked: true
            }
        }
    }
}
