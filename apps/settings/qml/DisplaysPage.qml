pragma ComponentBehavior: Bound

import HolonightSettings
import Holonight.Core
import Holonight.Controls
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

ColumnLayout {
    id: root

    required property DisplayArrangementModel arrangement
    property int selected: 0
    readonly property var monitors: arrangement.monitors
    spacing: HnMetrics.internalSpacing(HnControlSize.Normal)

    HnLabel {
        Layout.margins: 12
        rawText: qsTr("Drag displays to join their edges. Use Tab to select, arrow keys to move and Esc to cancel.")
    }

    Rectangle {
        id: canvas

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        color: HoloniightPalette.background
        clip: true
        enabled: root.arrangement.editable
        property int dragging: -1
        property rect frozen
        Connections {
            target: root.arrangement
            function onSnapshotReplaced() {
                canvas.dragging = -1
                root.selected = 0
            }
        }
        readonly property rect bounds: dragging >= 0 ? frozen : root.arrangement.bounds
        readonly property real ratio: Math.min(width / Math.max(1, bounds.width), height / Math.max(1, bounds.height)) * 0.72

        Repeater {
            model: root.monitors.length
            delegate: Rectangle {
                id: screenTile
                objectName: "displayTile-" + index

                required property int index
                readonly property var monitor: root.monitors[index]
                readonly property rect geometry: monitor?.rect ?? Qt.rect(0, 0, 0, 0)
                readonly property bool selected: root.selected === index
                readonly property string dimensions: qsTr("%1 × %2").arg(geometry.width).arg(geometry.height)
                x: (canvas.width - canvas.bounds.width * canvas.ratio) / 2 + (geometry.x - canvas.bounds.x) * canvas.ratio
                y: (canvas.height - canvas.bounds.height * canvas.ratio) / 2 + (geometry.y - canvas.bounds.y) * canvas.ratio
                width: geometry.width * canvas.ratio
                height: geometry.height * canvas.ratio
                z: selected ? 1 : 0
                color: selected ? HoloniightPalette.primary : HoloniightPalette.surfaceRaised
                border.color: activeFocus ? HoloniightPalette.borderFocus : HoloniightPalette.borderPassive
                border.width: activeFocus ? HnMetrics.focusBorderWidth : 1
                activeFocusOnTab: true
                clip: true
                Accessible.role: Accessible.Button
                Accessible.name: (monitor?.description ?? "") + " " + dimensions
                Accessible.description: qsTr("Position %1, %2. Use arrow keys to move.").arg(geometry.x).arg(geometry.y)
                Accessible.onPressAction: forceActiveFocus()
                onActiveFocusChanged: if (activeFocus) root.selected = index
                Keys.onLeftPressed: root.arrangement.step(index, -1, 0)
                Keys.onRightPressed: root.arrangement.step(index, 1, 0)
                Keys.onUpPressed: root.arrangement.step(index, 0, -1)
                Keys.onDownPressed: root.arrangement.step(index, 0, 1)
                Keys.onEscapePressed: {
                    canvas.dragging = -1
                    root.arrangement.cancel()
                }

                HnLabel {
                    anchors.centerIn: parent
                    rawText: (screenTile.monitor?.name ?? "") + "\n" + screenTile.dimensions
                    horizontalAlignment: Text.AlignHCenter
                    color: screenTile.selected ? HoloniightPalette.onPrimary : HoloniightPalette.textPrimary
                }

                MouseArea {
                    anchors.fill: parent
                    property point start
                    property point origin
                    onPressed: mouse => {
                        screenTile.forceActiveFocus()
                        start = mapToItem(canvas, mouse.x, mouse.y)
                        origin = Qt.point(screenTile.geometry.x, screenTile.geometry.y)
                        canvas.frozen = canvas.bounds
                        canvas.dragging = screenTile.index
                    }
                    onPositionChanged: mouse => {
                        if (canvas.dragging !== screenTile.index)
                            return
                        const p = mapToItem(canvas, mouse.x, mouse.y)
                        root.arrangement.move(screenTile.index, Qt.point(origin.x + (p.x - start.x) / canvas.ratio,
                                                                        origin.y + (p.y - start.y) / canvas.ratio),
                                              Math.round(12 / canvas.ratio))
                    }
                    onReleased: canvas.dragging = -1
                    onCanceled: canvas.dragging = -1
                }
            }
        }
    }

    HnLabel {
        Layout.leftMargin: 16
        rawText: root.monitors[root.selected]?.description ?? ""
    }

    HnLabel {
        Layout.leftMargin: 16
        visible: root.arrangement.message.length > 0
        color: HoloniightPalette.warning
        rawText: root.arrangement.message
    }

    RowLayout {
        Layout.margins: 12
        Controls.Button {
            text: qsTr("Reset arrangement")
            objectName: "resetArrangement"
            enabled: root.arrangement.editable
            onClicked: root.arrangement.reset()
        }
        Item { Layout.fillWidth: true }
        Controls.Button {
            text: qsTr("Cancel")
            enabled: root.arrangement.editable && root.arrangement.dirty
            onClicked: root.arrangement.cancel()
        }
        Controls.Button {
            text: qsTr("Apply")
            objectName: "applyArrangement"
            enabled: root.arrangement.canApply
            onClicked: root.arrangement.apply()
        }
    }
}
