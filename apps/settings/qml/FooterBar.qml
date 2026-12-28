pragma ComponentBehavior: Bound

import Holonight.Controls
import Holonight.Core
import HolonightSettings
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

Rectangle {
    id: root

    required property SettingsSaveCoordinator saveCoordinator
    required property ShellStatusService shellStatus
    required property string appVersion

    implicitHeight: 56
    color: HoloniightPalette.surfaceRaised

    HnActionBar {
        id: actions
        objectName: "footerActionBar"
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        dividerVisible: false

        leadingContent: RowLayout {
            id: statusRow
            readonly property real remaining: actions.width - ((actions.trailingItem as Item)?.implicitWidth ?? 0)
                - 8 - shellIndicator.implicitWidth - versionLabel.implicitWidth
            spacing: remaining < 40 && result.text ? 4 : 10
            HoverHandler { id: hover }

            HnStatusIndicator {
                id: shellIndicator
                objectName: "shellStatusIndicator"
                Layout.preferredHeight: 36
                status: root.shellStatus.shellRunning ? HnStatusIndicator.Success : HnStatusIndicator.Warning
                text: root.shellStatus.statusText
            }

            HnLabel {
                id: versionLabel
                role: HnTypographyRole.Caption
                rawText: qsTr("v%1").arg(root.appVersion)
            }

            HnLabel {
                id: result
                objectName: "saveResultText"
                // Reserve the trailing actions before the shared bar distributes space.
                Layout.maximumWidth: Math.max(0, statusRow.remaining - 2 * statusRow.spacing)
                elide: Text.ElideRight
                Controls.ToolTip.visible: truncated && hover.hovered
                Controls.ToolTip.text: result.text
                role: HnTypographyRole.Caption
                rawText: root.saveCoordinator.resultText
            }
        }

        trailingContent: RowLayout {
            spacing: 8

            Controls.Button {
                objectName: "reviewConflictsButton"
                text: qsTr("Review conflicts")
                visible: root.saveCoordinator.conflicts.length > 0
                enabled: !root.saveCoordinator.isBusy
                onClicked: errorDialog.open()
            }

            Controls.Button {
                objectName: "discardChangesButton"
                text: qsTr("Discard Changes")
                enabled: root.saveCoordinator.isDirty && !root.saveCoordinator.isBusy
                Layout.preferredHeight: 36
                onClicked: root.saveCoordinator.discard()
            }

            Controls.Button {
                objectName: "saveButton"
                text: qsTr("Save")
                enabled: root.saveCoordinator.isDirty && !root.saveCoordinator.isBusy
                highlighted: true
                Layout.preferredHeight: 36
                onClicked: root.saveCoordinator.save()
            }
        }
    }

    SettingsDialog {
        id: errorDialog
        objectName: "conflictDialog"
        title: qsTr("External Change Detected")
        readonly property bool hasShortcuts: root.saveCoordinator.conflicts.some(row => row.changes !== undefined)
        width: hasShortcuts ? Math.min(760, root.width - 48) : 440
        onDismissClicked: root.saveCoordinator.cancelConflict()

        contentItem: Controls.ScrollView {
            id: conflictScroll
            implicitHeight: Math.min(errorDialog.hasShortcuts ? (root.Window.window?.height ?? 800) - 208 : 320, conflictContent.implicitHeight)
            contentWidth: availableWidth
            contentHeight: conflictContent.implicitHeight
            function showControl(control: Item) {
                const bar = Controls.ScrollBar.vertical;
                const top = control.mapToItem(conflictContent, 0, 0).y;
                const bottom = top + control.height + 4;
                if (bottom > bar.position * contentHeight + availableHeight)
                    bar.position = Math.min(1 - bar.size, (bottom - availableHeight) / contentHeight);
                else if (top < bar.position * contentHeight + 4)
                    bar.position = Math.max(0, (top - 4) / contentHeight);
            }

            ColumnLayout {
                id: conflictContent
                width: conflictScroll.availableWidth
                Repeater {
                    model: root.saveCoordinator.conflicts
                    delegate: ColumnLayout {
                        id: conflictRow
                        required property var modelData
                        readonly property bool shortcuts: modelData.changes !== undefined
                        Layout.fillWidth: true
                        HnLabel {
                            Layout.fillWidth: true
                            rawText: conflictRow.modelData.domain + (conflictRow.shortcuts ? " — " : ": ") + conflictRow.modelData.label
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            visible: !conflictRow.shortcuts
                            wrapMode: Text.WordWrap
                            rawText: conflictRow.shortcuts ? "" : qsTr("Before: %1\nExternal: %2\nPending: %3").arg(conflictRow.modelData.baseline).arg(conflictRow.modelData.disk).arg(conflictRow.modelData.pending)
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            visible: conflictRow.shortcuts && conflictRow.modelData.sameSettings
                            rawText: qsTr("The file changed without changing shortcut settings.")
                        }
                        Controls.Button {
                            id: details
                            visible: conflictRow.shortcuts
                            checkable: true
                            text: checked ? qsTr("Hide baseline") : qsTr("Show baseline")
                            onActiveFocusChanged: if (activeFocus) conflictScroll.showControl(this)
                            Connections {
                                target: errorDialog
                                function onAboutToHide() { details.checked = false; }
                            }
                        }
                        Repeater {
                            model: conflictRow.modelData.changes ?? []
                            delegate: ShortcutComparison {
                                Layout.fillWidth: true
                                baselineVisible: details.checked
                                dialog: errorDialog
                                coordinator: root.saveCoordinator
                                onRevealControl: control => conflictScroll.showControl(control)
                            }
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            visible: conflictRow.shortcuts
                            color: HoloniightPalette.warning
                            rawText: qsTr("This affects the entire shortcut profile. Keeping pending changes overwrites external edits on save. Accepting external changes discards your pending edits.")
                        }
                        RowLayout {
                            Controls.Button {
                                onActiveFocusChanged: if (activeFocus && conflictRow.shortcuts) conflictScroll.showControl(this)
                                text: qsTr("Keep pending")
                                onClicked: root.saveCoordinator.resolveConflict(conflictRow.modelData.domain, conflictRow.modelData.property, true)
                            }
                            Controls.Button {
                                onActiveFocusChanged: if (activeFocus && conflictRow.shortcuts) conflictScroll.showControl(this)
                                text: qsTr("Accept external")
                                onClicked: root.saveCoordinator.resolveConflict(conflictRow.modelData.domain, conflictRow.modelData.property, false)
                            }
                        }
                    }
                }
            }
        }

    }

    Connections {
        function onConflictsChanged() {
            if (root.saveCoordinator.conflicts.length === 0)
                errorDialog.close();
        }

        function onConflictDomainChanged() {
            if (root.saveCoordinator.conflictDomain !== "")
                errorDialog.open();
        }

        target: root.saveCoordinator
    }
}
