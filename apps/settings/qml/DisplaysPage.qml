pragma ComponentBehavior: Bound

import HolonightSettings
import Holonight.Core
import Holonight.Controls
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

Controls.ScrollView {
    id: root

    required property DisplayArrangementModel arrangement
    readonly property int selected: arrangement.selected
    readonly property var config: arrangement.configuration
    readonly property var presets: [100, 110, 120, 125, 130, 140, 150, 175, 200, 225, 250, 300]
    property bool custom: false
    onSelectedChanged: custom = false
    clip: true
    contentWidth: availableWidth
    contentHeight: column.height
    Keys.onEscapePressed: {
        canvas.dragging = -1
        root.custom = false
        root.arrangement.cancel()
    }
    readonly property var monitors: arrangement.monitors
    ColumnLayout {
        id: column
        width: root.availableWidth
        height: Math.max(implicitHeight, root.availableHeight)
        spacing: HnMetrics.internalSpacing(HnControlSize.Normal)

        HnLabel {
            Layout.margins: 12
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            rawText: qsTr("Drag displays to join their edges. Use Tab to select, arrow keys to move and Esc to cancel.")
        }

        Rectangle {
            id: canvas

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 150
            Layout.preferredHeight: 150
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
                    root.custom = false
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
                    visible: monitor?.enabled ?? false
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
                    onActiveFocusChanged: if (activeFocus) root.arrangement.selected = index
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

        Repeater {
            model: root.arrangement.supportsEnablement ? root.monitors.length : 0
            delegate: RowLayout {
                id: inactive
                required property int index
                readonly property var monitor: root.monitors[index]
                visible: monitor?.enabled === false
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.fillWidth: true
                HnLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    rawText: qsTr("%1 (disabled)").arg(inactive.monitor?.name ?? "")
                }
                Controls.Button {
                    objectName: "enableDisplay-" + inactive.index
                    text: qsTr("Enable")
                    Accessible.name: qsTr("Enable %1").arg(inactive.monitor?.name ?? "")
                    enabled: root.arrangement.editable
                    onClicked: {
                        root.arrangement.setEnabled(inactive.index, true)
                        enabledSwitch.forceActiveFocus(Qt.TabFocusReason)
                    }
                }
            }
        }

        RowLayout {
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.fillWidth: true
            HnLabel {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                rawText: root.monitors[root.selected]?.description ?? ""
            }
            Controls.Switch {
                id: enabledSwitch
                objectName: "displayEnabled"
                visible: root.arrangement.supportsEnablement
                enabled: root.arrangement.editable && (root.config.canToggle ?? false)
                checked: root.monitors[root.selected]?.enabled ?? false
                text: qsTr("Enabled")
                onToggled: root.arrangement.setEnabled(root.selected, checked)
            }
        }

        GridLayout {
            visible: root.arrangement.configurable
            enabled: root.arrangement.editable && (root.monitors[root.selected]?.enabled ?? false)
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            columns: width < 410 ? 1 : 2
            columnSpacing: 16

            HnLabel { rawText: qsTr("Resolution") }
            Controls.ComboBox {
                objectName: "displayResolution"
                Layout.fillWidth: true
                Accessible.name: qsTr("Resolution")
                model: root.config.resolutions ?? []
                textRole: "label"
                currentIndex: root.config.resolution ?? -1
                enabled: count > 1
                onActivated: index => root.arrangement.setMode(model[index].id)
            }
            HnLabel { rawText: qsTr("Refresh rate") }
            Controls.ComboBox {
                objectName: "displayRefresh"
                Layout.fillWidth: true
                Accessible.name: qsTr("Refresh rate")
                model: root.config.rates ?? []
                textRole: "label"
                currentIndex: root.config.rate ?? -1
                enabled: count > 1
                onActivated: index => root.arrangement.setMode(model[index].id)
            }
            HnLabel { rawText: qsTr("Scale") }
            RowLayout {
                Layout.fillWidth: true
                Controls.ComboBox {
                    id: scaleBox
                    objectName: "displayScale"
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Scale")
                    model: root.presets.map(p => p + "%").concat([qsTr("Custom…")])
                    currentIndex: root.custom || !root.presets.includes(root.config.percentage)
                                  ? root.presets.length : root.presets.indexOf(root.config.percentage)
                    onActivated: index => {
                        root.custom = index === root.presets.length
                        if (root.custom) {
                            customScale.forceActiveFocus()
                            customScale.selectAll()
                        } else {
                            root.arrangement.setScale(root.presets[index])
                        }
                    }
                }
                Controls.TextField {
                    id: customScale
                    objectName: "displayCustomScale"
                    visible: scaleBox.currentIndex === root.presets.length
                    Accessible.name: qsTr("Custom scale percentage, 100 to 300")
                    Layout.preferredWidth: 90
                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                    text: String(root.config.percentage ?? 100)
                    onEditingFinished: {
                        const value = Number(text.replace(",", "."))
                        root.arrangement.setScale(isFinite(value) ? value : 0)
                        text = Qt.binding(() => String(root.config.percentage ?? 100))
                    }
                }
                HnLabel { visible: customScale.visible; rawText: "%" }
            }
            HnLabel { rawText: qsTr("Effective desktop size") }
            HnLabel {
                objectName: "displayEffectiveSize"
                readonly property var geometry: root.monitors[root.selected]?.rect
                rawText: qsTr("%1 × %2").arg(geometry?.width ?? 0).arg(geometry?.height ?? 0)
            }
        }

        HnLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            Layout.leftMargin: 16
            visible: root.arrangement.message.length > 0
            color: HoloniightPalette.warning
            rawText: root.arrangement.message
        }

        GridLayout {
            columns: width < 400 ? 2 : 4
            Layout.fillWidth: true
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
                onClicked: {
                    root.custom = false
                    root.arrangement.cancel()
                }
            }
            Controls.Button {
                text: qsTr("Apply")
                objectName: "applyArrangement"
                enabled: root.arrangement.canApply
                onClicked: root.arrangement.apply()
            }
        }
    }
}
