import QtQuick
import Holonight.Core

HnIcon {
    id: root
    required property string identifier
    readonly property var deviceType: {
        switch (identifier) {
        case "audio-headphones":
        case "audio-headset":
            return ["headphones", qsTr("Headphones")]
        case "audio-card":
        case "audio-speakers":
            return ["audio", qsTr("Audio device")]
        case "input-keyboard":
            return ["keybindings", qsTr("Keyboard")]
        case "input-mouse":
            return ["mouse", qsTr("Mouse")]
        case "input-gaming":
        case "input-gamepad":
            return ["gamepad", qsTr("Game controller")]
        case "phone":
            return ["phone", qsTr("Phone")]
        case "tablet":
            return ["phone", qsTr("Tablet")]
        case "computer":
            return ["computer", qsTr("Computer")]
        default:
            return ["bluetooth", qsTr("Bluetooth device")]
        }
    }
    source: "qrc:/HolonightSettings/settings-navigation/" + deviceType[0] + ".svg"
}
