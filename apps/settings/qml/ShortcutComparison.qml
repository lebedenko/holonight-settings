// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings
import "ShortcutFormat.js" as ShortcutFormat

ColumnLayout {
    id: group
    required property var modelData
    required property bool baselineVisible
    required property Controls.Dialog dialog
    required property SettingsSaveCoordinator coordinator
    signal revealControl(Item control)
    spacing: 8
    HnSeparator { Layout.fillWidth: true }
    HnLabel {
        Layout.fillWidth: true
        visible: !!rawText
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
                target: group.coordinator
                function onConflictsChanged() { field.revealed = false; }
            }
            Connections {
                target: group.dialog
                function onAboutToHide() { field.revealed = false; }
            }
            HnLabel {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.bold: true
                function heading(spoken: bool): string {
                    const key = field.modelData.combination;
                    return field.modelData.label + (key ? " — " + ShortcutFormat.format([key], spoken) : "");
                }
                rawText: heading(false)
                Accessible.name: heading(true)
            }
            GridLayout {
                Layout.fillWidth: true
                columns: group.width >= 560 ? 2 : 1
                columnSpacing: 16
                Repeater {
                    model: [1, 2, 0]
                    delegate: ColumnLayout {
                        id: cell
                        required property int modelData
                        readonly property int side: modelData
                        readonly property var values: field.modelData.values
                        readonly property bool changedValue: JSON.stringify(values[side]) !== JSON.stringify(values[0])
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        visible: side !== 0 || group.baselineVisible
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            function comparison(spoken: bool): string {
                                const value = field.revealed ? field.modelData.commands[cell.side] : cell.values[cell.side];
                                const label = [qsTr("Before"), qsTr("External"), qsTr("Pending")][cell.side];
                                return label + ": " + (typeof value === "string" ? value : ShortcutFormat.format(value, spoken));
                            }
                            rawText: comparison(false)
                            Accessible.name: comparison(true)
                        }
                        HnLabel {
                            visible: cell.side !== 0
                            role: HnTypographyRole.Caption
                            color: cell.changedValue ? HoloniightPalette.warning : HoloniightPalette.textSecondary
                            rawText: cell.changedValue ? qsTr("Changed") : qsTr("Unchanged")
                        }
                    }
                }
            }
            Controls.Button {
                onActiveFocusChanged: if (activeFocus) group.revealControl(this)
                visible: field.modelData.commands !== undefined
                text: field.revealed ? qsTr("Hide commands") : qsTr("Show commands")
                onClicked: field.revealed = !field.revealed
            }
        }
    }
}
