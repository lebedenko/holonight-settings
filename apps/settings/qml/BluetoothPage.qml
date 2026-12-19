import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Holonight.Core
import Holonight.Controls
import HolonightSettings

Item {
    id: root
    required property BluetoothController bluetoothController
    property string selectedDeviceId: ""
    readonly property var devices: bluetoothController.devices
    readonly property var selected: devices.find(device => device.id === root.selectedDeviceId) || ({})
    readonly property real listWidth: (layout.width - 22) * 0.45

    function reconcileSelection() {
        if (!devices.some(device => device.id === root.selectedDeviceId))
            selectedDeviceId = devices.find(device => device.connected || device.paired)?.id || ""
    }
    Component.onCompleted: reconcileSelection()
    onDevicesChanged: reconcileSelection()

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            spacing: 22
            RowLayout {
                Layout.preferredWidth: root.listWidth
                Layout.fillWidth: false
                spacing: 16
                HnSurfaceFrame {
                    implicitWidth: 68
                    implicitHeight: 68
                    fillColor: HoloniightPalette.surfaceSelected
                    borderColor: HoloniightPalette.borderPassive
                    HnIcon {
                        anchors.centerIn: parent
                        source: "qrc:/HolonightSettings/settings-navigation/bluetooth.svg"
                        iconState: HnIcon.Active
                        size: 44
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    HnLabel {
                        role: HnTypographyRole.Heading
                        rawText: qsTr("Bluetooth")
                    }
                    HnLabel {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: HoloniightPalette.textMuted
                        rawText: qsTr("Manage Bluetooth devices and settings")
                    }
                }
            }
            BluetoothAdapterCard {
                Layout.fillWidth: true
                controller: root.bluetoothController
            }
        }

        HnLabel {
            objectName: "bluetoothFeedback"
            Layout.fillWidth: true
            visible: rawText.length > 0
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            rawText: !root.bluetoothController.available ? qsTr("Bluetooth service unavailable") : !root.bluetoothController.adapters.length ? qsTr("No Bluetooth adapter") : root.bluetoothController.errorMessage
        }

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 22

            Controls.ScrollView {
                id: lists
                Layout.preferredWidth: root.listWidth
                Layout.fillWidth: false
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

                ColumnLayout {
                    width: lists.availableWidth
                    spacing: 16
                    BluetoothDeviceList {
                        Layout.fillWidth: true
                        spacious: lists.availableHeight >= 760
                        devices: root.devices
                        controller: root.bluetoothController
                        selectedId: root.selectedDeviceId
                        onSelectDevice: identifier => root.selectedDeviceId = identifier
                        onAddDevice: {
                            if (!controller.scanning)
                                controller.scan(true)
                            available.focusScan()
                            const viewport = lists.contentItem as Flickable
                            viewport.contentY = Math.min(available.y, Math.max(0, lists.contentHeight - lists.availableHeight))
                        }
                    }
                    BluetoothDeviceList {
                        id: available
                        nearby: true
                        Layout.fillWidth: true
                        spacious: lists.availableHeight >= 760
                        devices: root.devices
                        controller: root.bluetoothController
                        selectedId: root.selectedDeviceId
                        onSelectDevice: identifier => root.selectedDeviceId = identifier
                    }
                }
            }

            Controls.ScrollView {
                id: details
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

                BluetoothDeviceDetails {
                    width: details.availableWidth
                    spacious: details.availableHeight >= 760
                    height: Math.max(implicitHeight, details.availableHeight)
                    controller: root.bluetoothController
                    device: root.selected
                    onDeviceIdChanged: {
                        const viewport = details.contentItem as Flickable
                        if (viewport)
                            viewport.contentY = 0
                    }
                    onForgetDevice: identifier => {
                        forget.targetId = identifier
                        forget.open()
                    }
                }
            }
        }
    }
    Controls.Dialog {
        id: forget
        objectName: "bluetoothForgetDialog"
        property string targetId: ""
        title: qsTr("Forget this Bluetooth device?")
        modal: true
        anchors.centerIn: parent
        standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
        onAccepted: root.bluetoothController.action(targetId, "forget")
    }
    Controls.Dialog {
        id: pairing
        title: qsTr("Bluetooth pairing")
        modal: true
        anchors.centerIn: parent
        width: Math.min(root.width, 420)
        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
        onClosed: if (root.bluetoothController.interaction.id)
            root.bluetoothController.cancelPairing()
        contentItem: BluetoothPairing {
            controller: root.bluetoothController
        }
    }
    Connections {
        target: root.bluetoothController
        function onPairingRequested() {
            pairing.open();
        }
        function onChanged() {
            if (!root.bluetoothController.interaction.id)
                pairing.close();
        }
    }
}
