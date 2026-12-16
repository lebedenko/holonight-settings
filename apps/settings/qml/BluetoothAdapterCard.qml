import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Holonight.Controls
import Holonight.Core
import HolonightSettings

HnSurfaceFrame {
    id: root
    required property BluetoothController controller
    readonly property var adapter: controller.selectedAdapter
    implicitWidth: 320
    implicitHeight: row.implicitHeight + 28
    fillColor: HoloniightPalette.surfaceRaised

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 14
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            HnLabel {
                rawText: qsTr("Bluetooth")
            }
            HnLabel {
                Layout.fillWidth: true
                visible: !selector.visible
                role: HnTypographyRole.Caption
                color: HoloniightPalette.textMuted
                wrapMode: Text.WordWrap
                rawText: qsTr("Discover and connect to Bluetooth devices")
            }
            Controls.ComboBox {
                id: selector
                objectName: "bluetoothAdapterSelector"
                visible: root.controller.adapters.length > 1
                Layout.fillWidth: true
                Layout.preferredWidth: 150
                model: root.controller.adapters
                textRole: "alias"
                valueRole: "id"
                currentIndex: root.controller.adapters.findIndex(adapter => adapter.id === root.controller.selectedId)
                onActivated: root.controller.selectAdapter(currentValue)
            }
        }
        Controls.ToolButton {
            enabled: power.enabled
            text: qsTr("Adapter settings")
            display: Controls.AbstractButton.IconOnly
            icon.color: HoloniightPalette.textPrimary
            icon.source: "qrc:/HolonightSettings/settings-navigation/advanced.svg"
            Controls.ToolTip.text: text
            Controls.ToolTip.visible: hovered
            onClicked: settings.open()
        }
        Controls.Switch {
            id: power
            objectName: "bluetoothPower"
            Accessible.name: qsTr("Bluetooth")
            enabled: root.controller.available && root.controller.adapters.length > 0 && !root.adapter.busy
            checked: root.adapter.powered || false
            onToggled: root.controller.power(checked)
        }
    }

    Controls.Popup {
        id: settings
        x: root.width - width
        y: root.height + 4
        width: root.width
        padding: 18
        modal: true
        onOpened: computer.text = root.adapter.alias || ""
        contentItem: ColumnLayout {
            spacing: 10
            enabled: power.enabled
            HnLabel {
                rawText: qsTr("Computer name")
            }
            RowLayout {
                Controls.TextField {
                    id: computer
                    Layout.fillWidth: true
                    onAccepted: apply.click()
                }
                Controls.Button {
                    id: apply
                    text: qsTr("Rename")
                    enabled: computer.text.trim().length > 0
                    onClicked: {
                        root.controller.renameAdapter(computer.text)
                        settings.close()
                    }
                }
            }
            Controls.Switch {
                text: qsTr("Visible for 3 minutes")
                enabled: power.checked
                checked: root.adapter.discoverable || false
                onToggled: root.controller.discoverable(checked)
            }
        }
    }
}
