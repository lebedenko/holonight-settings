// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import Holonight.Core
import Holonight.Controls
import "ShortcutFormat.js" as ShortcutFormat

Flow {
    id: root
    required property var combinations
    property string fallback: qsTr("Not assigned")
    property bool prominent: false
    readonly property real preferredWidth: combinations.length ? Array.from(children).reduce((sum, item) => sum + (item.naturalWidth ?? 0), 0) : empty.implicitWidth
    readonly property string text: combinations.length ? ShortcutFormat.format(combinations, false) : fallback
    Accessible.role: Accessible.StaticText
    Accessible.name: combinations.length ? ShortcutFormat.format(combinations, true) : fallback
    spacing: 4

    HnKeySequenceLabel {
        id: empty
        visible: !root.combinations.length
        text: root.fallback
        font.family: HolonightTheme.uiFont
        font.pointSize: HolonightTheme.bodySize
        font.italic: true
        wrap: true
        width: Math.min(implicitWidth, root.width)
        Accessible.ignored: true
    }
    Repeater {
        model: root.combinations
        delegate: Flow {
            id: group
            required property string modelData
            required property int index
            // A wrapped Flow reports its current line width. Measure the unwrapped
            // keycaps so that alternatives can grow back after a window resize.
            readonly property real naturalWidth: Array.from(children).reduce((total, child) =>
                total + (child.visible && child.implicitWidth ? child.implicitWidth + spacing : 0), 0) - spacing
            width: Math.max(0, Math.min(naturalWidth, root.width))
            spacing: 4
            HnLabel {
                visible: group.index > 0
                rawText: qsTr("or")
                Accessible.ignored: true
            }
            Repeater {
                model: ShortcutFormat.format([group.modelData], false).split("+")
                delegate: HnKeyHint {
                    required property string modelData
                    text: modelData
                    width: Math.min(implicitWidth, root.width)
                    wrap: true
                    font.pointSize: HolonightTheme.bodySize * (root.prominent ? 1.4 : 1)
                    foregroundColor: HoloniightPalette.textPrimary
                    Accessible.ignored: true
                }
            }
        }
    }
}
