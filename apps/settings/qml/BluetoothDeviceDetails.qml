pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Holonight.Controls
import Holonight.Core
import HolonightSettings

HnSurfaceFrame {
    id: root
    required property BluetoothController controller
    required property var device
    property bool spacious: false
    readonly property string deviceId: device.id || ""
    signal forgetDevice(string identifier)

    implicitHeight: (deviceId ? column.implicitHeight : empty.implicitHeight) + 36
    fillColor: HoloniightPalette.surfaceRaised
    onDeviceIdChanged: {
        editor.visible = false
        tabs.currentIndex = 0
    }

    HnLabel {
        id: empty
        anchors.centerIn: parent
        width: parent.width - 36
        visible: !root.deviceId
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: HoloniightPalette.textMuted
        rawText: root.controller.selectedAdapter.powered ? qsTr("Select a device or choose Add Device to get started.") : qsTr("Turn on Bluetooth to discover and connect to devices.")
    }

    ColumnLayout {
        id: column
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 18
        width: parent.width - 36
        visible: !!root.deviceId
        spacing: root.spacious ? 28 : 18

        RowLayout {
            spacing: 18
            HnSurfaceFrame {
                implicitWidth: 88
                implicitHeight: 88
                fillColor: HoloniightPalette.surfaceElevated
                borderWidth: 0
                BluetoothDeviceIcon {
                    id: deviceIcon
                    anchors.centerIn: parent
                    identifier: root.device.icon || ""
                    size: 54
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                RowLayout {
                    HnLabel {
                        Layout.fillWidth: true
                        role: HnTypographyRole.Subheading
                        rawText: root.device.name || ""
                        elide: Text.ElideRight
                        Controls.ToolTip.visible: truncated && hover.hovered
                        Controls.ToolTip.text: rawText
                        HoverHandler {
                            id: hover
                        }
                    }
                    Controls.ToolButton {
                        objectName: "bluetoothEditName"
                        text: qsTr("Rename device")
                        display: Controls.AbstractButton.IconOnly
                        icon.color: HoloniightPalette.textPrimary
                        icon.source: "qrc:/HolonightSettings/settings-navigation/pencil.svg"
                        enabled: !root.device.busy
                        onClicked: {
                            editor.visible = !editor.visible
                            if (editor.visible) {
                                nameField.text = root.device.name
                                nameField.forceActiveFocus()
                                nameField.selectAll()
                            }
                        }
                    }
                }
                BluetoothStatus {
                    Layout.fillWidth: true
                    device: root.device
                }
                Controls.Button {
                    objectName: "bluetoothDeviceAction"
                    enabled: !root.device.busy && !!root.controller.selectedAdapter.powered
                    highlighted: true
                    Layout.minimumWidth: 150
                    text: root.device.connected ? qsTr("Disconnect") : root.device.paired ? qsTr("Connect") : qsTr("Pair")
                    onClicked: root.controller.action(root.deviceId, root.device.connected ? "disconnect" : root.device.paired ? "connect" : "pair")
                }
            }
        }

        RowLayout {
            id: editor
            visible: false
            enabled: !root.device.busy
            Controls.TextField {
                id: nameField
                objectName: "bluetoothName"
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                placeholderText: qsTr("Device name")
                Keys.onEscapePressed: editor.visible = false
                onAccepted: rename.click()
            }
            Controls.Button {
                id: rename
                objectName: "bluetoothRename"
                text: qsTr("Rename")
                enabled: nameField.text.trim().length > 0
                onClicked: {
                    root.controller.action(root.deviceId, "rename", nameField.text)
                    editor.visible = false
                }
            }
            Controls.Button {
                text: qsTr("Reset")
                onClicked: {
                    root.controller.action(root.deviceId, "rename", "")
                    editor.visible = false
                }
            }
        }

        Controls.TabBar {
            id: tabs
            objectName: "bluetoothTabs"
            Layout.fillWidth: true
            Controls.TabButton {
                text: qsTr("General")
            }
            Controls.TabButton {
                text: qsTr("Services")
            }
            Controls.TabButton {
                text: qsTr("Advanced")
            }
        }

        HnSurfaceFrame {
            Layout.fillWidth: true
            fillColor: HoloniightPalette.surfaceElevated
            implicitHeight: info.implicitHeight + 28
            ColumnLayout {
                id: info
                anchors.fill: parent
                anchors.margins: 14
                spacing: 12
                Repeater {
                    model: {
                        const d = root.device
                        const unknown = qsTr("Unknown")
                        if (tabs.currentIndex === 1)
                            return [[qsTr("Services"), (d.services || []).join("\n") || qsTr("None reported")]]
                        if (tabs.currentIndex === 2)
                            return [[qsTr("Class"), d.deviceClass ?? unknown], [qsTr("Appearance"), d.appearance ?? unknown],
                                    [qsTr("RSSI"), d.rssi == null ? unknown : qsTr("%1 dBm").arg(d.rssi)],
                                    [qsTr("Bonded"), d.bonded ? qsTr("Yes") : qsTr("No")],
                                    [qsTr("UUIDs"), (d.uuids || []).join("\n") || qsTr("None reported")]]
                        return [[qsTr("Device type"), deviceIcon.deviceType[1]], [qsTr("Address"), d.address || unknown],
                                [qsTr("Address type"), d.addressType || unknown]]
                    }
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        HnLabel {
                            Layout.preferredWidth: info.width * 0.4
                            Layout.alignment: Qt.AlignTop
                            rawText: parent.modelData[0]
                            color: HoloniightPalette.textSecondary
                            wrapMode: Text.WordWrap
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            rawText: String(parent.modelData[1])
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }

        HnLabel {
            role: HnTypographyRole.Subheading
            rawText: qsTr("Settings")
        }
        HnSurfaceFrame {
            Layout.fillWidth: true
            implicitHeight: switches.implicitHeight + 20
            fillColor: HoloniightPalette.surfaceElevated
            GridLayout {
                id: switches
                anchors.fill: parent
                anchors.margins: 10
                enabled: !root.device.busy
                columns: 2
                HnLabel {
                    Layout.fillWidth: true
                    rawText: qsTr("Trusted")
                }
                Controls.Switch {
                    objectName: "bluetoothTrust"
                    Accessible.name: qsTr("Trusted")
                    checked: root.device.trusted || false
                    onToggled: root.controller.action(root.deviceId, "trust", checked)
                }
                HnLabel {
                    Layout.fillWidth: true
                    rawText: qsTr("Blocked")
                }
                Controls.Switch {
                    objectName: "bluetoothBlock"
                    Accessible.name: qsTr("Blocked")
                    checked: root.device.blocked || false
                    onToggled: root.controller.action(root.deviceId, "block", checked)
                }
            }
        }

        Controls.Button {
            objectName: "bluetoothForget"
            text: qsTr("Forget Device")
            enabled: !root.device.busy
            icon.source: "qrc:/HolonightSettings/settings-navigation/trash.svg"
            icon.color: HoloniightPalette.error
            palette.buttonText: HoloniightPalette.error
            onClicked: root.forgetDevice(root.deviceId)
        }
    }
}
