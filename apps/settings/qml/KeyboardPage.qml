// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings

Item {
    id: root
    required property ShellSettingsEditModel editModel
    required property KeyboardLayoutEditModel keyboard

    Controls.ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        padding: 24

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 16

            ColumnLayout {
                visible: root.keyboard.available
                enabled: !root.keyboard.saving
                Layout.fillWidth: true
                spacing: 10

                HnLabel {
                    rawText: qsTr("Keyboard layouts")
                    role: HnTypographyRole.Title
                }
                Repeater {
                    model: root.keyboard.names
                    delegate: RowLayout {
                        id: row
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        HnLabel {
                            rawText: row.modelData
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        Controls.Button {
                            text: "↑"
                            Accessible.name: qsTr("Move %1 up").arg(row.modelData)
                            enabled: row.index > 0
                            onClicked: root.keyboard.move(row.index, row.index - 1)
                        }
                        Controls.Button {
                            text: "↓"
                            Accessible.name: qsTr("Move %1 down").arg(row.modelData)
                            enabled: row.index + 1 < root.keyboard.names.length
                            onClicked: root.keyboard.move(row.index, row.index + 1)
                        }
                        Controls.Button {
                            text: qsTr("Remove")
                            Accessible.name: qsTr("Remove %1").arg(row.modelData)
                            enabled: root.keyboard.names.length > 1
                            onClicked: root.keyboard.remove(row.index)
                        }
                    }
                }
                Controls.Button {
                    objectName: "addKeyboardLayout"
                    text: qsTr("+ Add layout")
                    enabled: root.keyboard.names.length < 4
                    onClicked: picker.open()
                }
                HnSettingsRow {
                    Layout.fillWidth: true
                    titleText: qsTr("Default layout")
                    control: Component {
                        Controls.ComboBox {
                            model: root.keyboard.names
                            currentIndex: root.keyboard.initial
                            onActivated: root.keyboard.initial = currentIndex
                        }
                    }
                }
                HnSettingsRow {
                    Layout.fillWidth: true
                    titleText: qsTr("Switching shortcut")
                    control: Component {
                        Controls.ComboBox {
                            enabled: root.keyboard.names.length > 1
                            model: [qsTr("Super + Space"), qsTr("Alt + Shift"), qsTr("Ctrl + Shift"), qsTr("Both Shift keys")]
                            currentIndex: root.keyboard.shortcut
                            onActivated: root.keyboard.shortcut = currentIndex
                        }
                    }
                }
                HnSettingsRow {
                    Layout.fillWidth: true
                    titleText: qsTr("Remember layout")
                    descriptionText: root.keyboard.scope === 1 ? qsTr("Each application remembers its last selected keyboard layout until you log out.")
                        : root.keyboard.scope === 2 ? qsTr("Each window remembers its keyboard layout until you close it.")
                        : qsTr("All windows share the active keyboard layout.")
                    control: Component {
                        Controls.ComboBox {
                            model: [qsTr("Global"), qsTr("Per application"), qsTr("Per window")]
                            currentIndex: root.keyboard.scope
                            onActivated: root.keyboard.scope = currentIndex
                        }
                    }
                }
            }

            HnSettingsRow {
                Layout.fillWidth: true
                titleText: qsTr("Navigation style")
                descriptionText: qsTr("Shared by Files, the file chooser, and Bluetooth. Text editing remains conventional.")
                control: Component {
                    Controls.ComboBox {
                        objectName: "navigationStyleSelector"
                        model: [qsTr("Standard"), qsTr("Vim navigation")]
                        currentIndex: root.editModel.navigationStyle === "vim-navigation" ? 1 : 0
                        onActivated: root.editModel.navigationStyle = currentIndex === 1 ? "vim-navigation" : "standard"
                    }
                }
            }
            HnLabel {
                Layout.fillWidth: true
                rawText: root.editModel.document.diagnostics
                visible: rawText !== ""
                wrapMode: Text.WordWrap
            }
            Controls.Button {
                objectName: "resetNavigationStyle"
                text: qsTr("Reset navigation to default")
                onClicked: root.editModel.document.reset("navigationStyle")
            }
        }
    }

    Controls.Dialog {
        id: picker
        title: qsTr("Add layout")
        modal: true
        focus: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(480, root.width)
        height: Math.min(520, root.height)
        standardButtons: Controls.Dialog.Cancel
        onOpened: {
            searchField.clear();
            searchField.forceActiveFocus();
        }

        contentItem: ColumnLayout {
            Controls.TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: qsTr("Search by language, country or variant")
                KeyNavigation.down: results
                onAccepted: results.choose()
            }
            HnLabel {
                visible: !results.count
                rawText: qsTr("No matching layouts")
            }
            ListView {
                id: results
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: picker.visible ? root.keyboard.search(searchField.text) : []
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
                function choose(): void {
                    if (currentIndex >= 0) {
                        root.keyboard.add(model[currentIndex].id);
                        picker.close();
                    }
                }
                Keys.onReturnPressed: choose()
                Keys.onEnterPressed: choose()
                delegate: HnListDelegate {
                    required property var modelData
                    required property int index
                    width: results.width
                    text: modelData.label + "  ·  " + modelData.layout + (modelData.variant ? " (" + modelData.variant + ")" : "")
                    currentItemSelects: false
                    keyboardCursor: results.activeFocus && results.currentIndex === index
                    onClicked: {
                        results.currentIndex = index;
                        results.choose();
                    }
                }
            }
        }
    }
}
