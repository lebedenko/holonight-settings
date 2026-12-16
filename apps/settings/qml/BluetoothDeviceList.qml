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
    required property var devices
    required property string selectedId
    property bool spacious: false
    property bool nearby: false
    readonly property bool powered: controller.available && !!controller.selectedAdapter.powered

    readonly property bool scanning: powered && controller.scanning

    signal selectDevice(string identifier)
    signal addDevice()

    implicitHeight: column.implicitHeight + 24
    fillColor: HoloniightPalette.surfaceRaised

    // Keep delegates and keyboard focus alive across signal-strength updates.
    ListModel {
        id: rows
        dynamicRoles: true
    }
    function syncDevices() {
        const desired = devices.filter(device => nearby === !(device.connected || device.paired))
        for (let i = 0; i < desired.length; ++i) {
            let j = i
            while (j < rows.count && rows.get(j).record.id !== desired[i].id)
                ++j
            if (j === rows.count)
                rows.insert(i, {record: desired[i]})
            else {
                if (i !== j)
                    rows.move(j, i, 1)
                rows.set(i, {record: desired[i]})
            }
        }
        if (rows.count > desired.length)
            rows.remove(desired.length, rows.count - desired.length)
    }
    Component.onCompleted: syncDevices()
    onDevicesChanged: syncDevices()

    function focusScan() {
        scan.forceActiveFocus()
    }

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 12
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            Layout.bottomMargin: 6
            HnLabel {
                Layout.fillWidth: true
                role: HnTypographyRole.Subheading
                rawText: root.nearby ? qsTr("Available Devices") : qsTr("My Devices")
                wrapMode: Text.WordWrap
            }
            Controls.Button {
                visible: !root.nearby
                objectName: root.nearby ? "" : "bluetoothAdd"
                text: qsTr("Add Device")
                icon.color: HoloniightPalette.textPrimary
                icon.source: "qrc:/HolonightSettings/settings-navigation/plus.svg"
                enabled: root.powered
                onClicked: root.addDevice()
            }
            Controls.BusyIndicator {
                visible: running
                running: root.nearby && root.scanning
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
            }
            Controls.Button {
                id: scan
                visible: root.nearby
                objectName: root.nearby ? "bluetoothScan" : ""
                text: root.scanning ? qsTr("Stop scan") : qsTr("Start scan")
                enabled: root.powered
                onClicked: root.controller.scan(!root.scanning)
            }
        }
        HnLabel {
            visible: !rows.count
            Layout.fillWidth: true
            Layout.margins: 8
            color: HoloniightPalette.textMuted
            wrapMode: Text.WordWrap
            rawText: !root.nearby ? qsTr("No saved devices") : root.scanning ? qsTr("Scanning…") : qsTr("No nearby devices")
        }
        Repeater {
            model: rows
            delegate: Controls.ItemDelegate {
                id: row
                required property var record
                objectName: "bluetoothRow-" + record.id
                Layout.fillWidth: true
                padding: root.spacious ? 16 : 10
                Accessible.name: record.name
                highlighted: record.id === root.selectedId
                onClicked: root.selectDevice(record.id)
                background: HnSurfaceFrame {
                    surfaceRole: HnSurfaceRole.Control
                    borderColor: row.visualFocus || row.highlighted ? HoloniightPalette.borderFocus : "transparent"
                    fillColor: row.highlighted ? HoloniightPalette.surfaceSelected : row.hovered ? HoloniightPalette.surfaceHover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 14
                    BluetoothDeviceIcon {
                        identifier: row.record.icon
                        size: 32
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        HnLabel {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            rawText: row.record.name
                        }
                        BluetoothStatus {
                            visible: !root.nearby
                            Layout.fillWidth: true
                            device: row.record
                        }
                        HnLabel {
                            visible: root.nearby && (row.record.busy || row.record.rssi != null)
                            role: HnTypographyRole.Caption
                            color: HoloniightPalette.textMuted
                            rawText: row.record.busy ? qsTr("Working…") : qsTr("%1 dBm").arg(row.record.rssi ?? 0)
                        }
                    }
                    HnIcon {
                        visible: !root.nearby
                        size: 18
                        source: "qrc:/HolonightSettings/settings-navigation/chevron.svg"
                    }
                    Controls.Button {
                        visible: root.nearby
                        text: qsTr("Pair")
                        enabled: root.powered && !row.record.busy
                        Layout.minimumWidth: 84
                        onClicked: {
                            root.selectDevice(row.record.id)
                            root.controller.action(row.record.id, "pair")
                        }
                    }
                }
            }
        }
        HnLabel {
            visible: root.nearby
            Layout.fillWidth: true
            Layout.margins: 6
            role: HnTypographyRole.Caption
            color: HoloniightPalette.textMuted
            wrapMode: Text.WordWrap
            rawText: qsTr("Make sure the device is in pairing mode and nearby.")
        }
    }
}
