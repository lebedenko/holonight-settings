// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import Holonight.Core
import Holonight.Controls
import "ShortcutFormat.js" as ShortcutFormat

Flow {
    id: root
    required property var combinations
    property string fallback: qsTr("Not assigned")
    property bool prominent: false
    property bool grid: false
    readonly property var displayed: grid ? combinations.map(ShortcutFormat.gridCombination) : combinations
    readonly property real preferredWidth: combinations.length
        ? Array.from(children).reduce((sum, item) => sum + (item.naturalWidth ?? 0), 0)
          + (grid ? spacing * (combinations.length - 1) : 0)
        : empty.implicitWidth
    readonly property string text: combinations.length ? ShortcutFormat.format(displayed, false) : fallback
    Accessible.role: Accessible.StaticText
    Accessible.name: combinations.length ? ShortcutFormat.format(combinations, true) : fallback
    spacing: 4

    // Flow packs in reading order. Shift each completed line as a unit.
    component LineShift: Translate {
        required property Flow flow
        required property Item item
        // This moves the transform, leaving the position managed by Flow intact.
        // qmllint disable Quick.layout-positioning
        x: {
            if (!root?.grid || !flow || !item)
                return 0;
            let end = 0;
            for (const child of flow.children) {
                if (child.visible && child.y === item.y)
                    end = Math.max(end, child.x + child.width);
            }
            return flow.width - end;
        }
        // qmllint enable Quick.layout-positioning
    }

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
        model: root.displayed
        delegate: Flow {
            id: group
            required property string modelData
            required property int index
            // A wrapped Flow reports its current line width. Measure the unwrapped
            // keycaps so that alternatives can grow back after a window resize.
            readonly property real naturalWidth: Array.from(children).reduce((total, child) =>
                total + (child.visible && child.implicitWidth ? child.implicitWidth + spacing : 0), 0) - spacing
            width: Math.max(0, Math.min(naturalWidth, root.width))
            transform: LineShift { flow: root; item: group }
            spacing: 4
            HnLabel {
                id: alternative
                transform: LineShift { flow: group; item: alternative }
                visible: group.index > 0
                rawText: qsTr("or")
                Accessible.ignored: true
            }
            Repeater {
                model: ShortcutFormat.format([group.modelData], false).split("+")
                delegate: HnKeyHint {
                    id: cap
                    required property string modelData
                    required property int index
                    transform: LineShift { flow: group; item: cap }
                    readonly property string explanation: !root.grid || index !== 0 ? ""
                        : text === "Hyper" ? qsTr("Hyper = Super + Ctrl + Alt + Shift")
                        : text === "Meh" ? qsTr("Meh = Ctrl + Alt + Shift") : ""
                    HoverHandler { id: hover; enabled: !!cap.explanation }
                    Controls.ToolTip.visible: hover.hovered && !!explanation
                    Controls.ToolTip.text: explanation
                    text: modelData
                    width: root.grid ? implicitWidth : Math.min(implicitWidth, root.width)
                    wrap: !root.grid && (!root.prominent || implicitWidth > root.width)
                    font.pointSize: HolonightTheme.bodySize * (root.prominent ? 1.4 : 1)
                    foregroundColor: HoloniightPalette.textPrimary
                    Accessible.ignored: true
                }
            }
        }
    }
}
