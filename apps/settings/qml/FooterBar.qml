pragma ComponentBehavior: Bound

import Holonight.Controls
import Holonight.Core
import HolonightSettings
import QtQuick
import "ShortcutFormat.js" as ShortcutFormat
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
        objectName: "footerActionBar"
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        dividerVisible: false

        leadingContent: RowLayout {
            spacing: 10

            HnStatusIndicator {
                objectName: "shellStatusIndicator"
                Layout.preferredHeight: 36
                status: root.shellStatus.shellRunning ? HnStatusIndicator.Success : HnStatusIndicator.Warning
                text: root.shellStatus.statusText
            }

            HnLabel {
                role: HnTypographyRole.Caption
                rawText: qsTr("v%1").arg(root.appVersion)
            }

            HnLabel {
                objectName: "saveResultText"
                role: HnTypographyRole.Caption
                rawText: root.saveCoordinator.resultText
            }
        }

        trailingContent: RowLayout {
            spacing: 8

            Controls.Button {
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

    Controls.Dialog {
        id: errorDialog
        objectName: "conflictDialog"

        property string errorMessage: ""

        modal: true
        width: 440
        padding: 20
        anchors.centerIn: Controls.Overlay.overlay

        background: HnSurfaceFrame {
            surfaceRole: HnSurfaceRole.Popup
            fillColor: HoloniightPalette.surfaceRaised
            borderColor: HoloniightPalette.borderFocus
        }

        header: Item {
            implicitHeight: 56

            HnLabel {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                verticalAlignment: Text.AlignVCenter
                role: HnTypographyRole.Title
                rawText: qsTr("External Change Detected")
            }
        }

        contentItem: Controls.ScrollView {
            id: conflictScroll
            implicitHeight: Math.min(320, conflictContent.implicitHeight)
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
                        Repeater {
                            model: conflictRow.modelData.changes ?? []
                            delegate: ColumnLayout {
                                id: group
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.topMargin: 8

                                HnLabel {
                                    Layout.fillWidth: true
                                    visible: rawText.length > 0
                                    role: HnTypographyRole.Subheading
                                    wrapMode: Text.Wrap
                                    rawText: group.modelData.name
                                }
                                Repeater {
                                    model: group.modelData.fields
                                    delegate: ColumnLayout {
                                        id: field
                                        required property var modelData
                                        property bool revealed: false
                                        Layout.fillWidth: true

                                        Connections {
                                            target: root.saveCoordinator
                                            function onConflictsChanged() { field.revealed = false; }
                                        }
                                        Connections {
                                            target: errorDialog
                                            function onAboutToHide() { field.revealed = false; }
                                        }
                                        HnLabel {
                                            Layout.fillWidth: true
                                            wrapMode: Text.Wrap
                                            role: HnTypographyRole.Subheading
                                            function heading(spoken: bool): string {
                                                const key = field.modelData.combination;
                                                return field.modelData.label + (key ? " — " + ShortcutFormat.format([key], spoken) : "");
                                            }
                                            rawText: heading(false)
                                            Accessible.name: heading(true)
                                        }
                                        Repeater {
                                            model: [qsTr("Before"), qsTr("External"), qsTr("Pending")]
                                            delegate: HnLabel {
                                                required property int index
                                                required property string modelData
                                                Layout.fillWidth: true
                                                wrapMode: Text.Wrap
                                                function comparison(spoken: bool): string {
                                                    const value = field.revealed ? field.modelData.commands[index] : field.modelData.values[index];
                                                    return modelData + ": " + (typeof value === "string" ? value : ShortcutFormat.format(value, spoken));
                                                }
                                                rawText: comparison(false)
                                                Accessible.name: comparison(true)
                                            }
                                        }
                                        Controls.Button {
                                            onActiveFocusChanged: if (activeFocus) conflictScroll.showControl(this)
                                            visible: field.modelData.commands !== undefined
                                            text: field.revealed ? qsTr("Hide commands") : qsTr("Show commands")
                                            onClicked: field.revealed = !field.revealed
                                        }
                                    }
                                }
                            }
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            visible: conflictRow.shortcuts
                            rawText: qsTr("Your choice applies to the entire shortcut profile.")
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

        footer: Item {
            implicitHeight: 64

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.bottomMargin: 12
                spacing: 8

                Item {
                    Layout.fillWidth: true
                }

                Controls.Button {
                    text: qsTr("Cancel")
                    onClicked: {
                        root.saveCoordinator.cancelConflict();
                        errorDialog.close();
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
