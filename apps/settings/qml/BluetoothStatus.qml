import QtQuick
import QtQuick.Layouts
import Holonight.Core

RowLayout {
    id: root
    required property var device

    Rectangle {
        implicitWidth: 9
        implicitHeight: 9
        radius: 5
        color: root.device.connected ? HoloniightPalette.success : HoloniightPalette.textMuted
    }
    HnLabel {
        Layout.fillWidth: true
        role: HnTypographyRole.Caption
        color: HoloniightPalette.textSecondary
        rawText: root.device.busy ? qsTr("Working…") : root.device.connected ? qsTr("Connected") : root.device.paired ? qsTr("Paired") : qsTr("Available")
        elide: Text.ElideRight
    }
    HnLabel {
        visible: root.device.battery != null
        rawText: qsTr("%1%").arg(root.device.battery ?? 0)
    }
    HnIcon {
        visible: root.device.battery != null
        source: "qrc:/HolonightSettings/settings-navigation/battery.svg"
        size: 19
    }
}
