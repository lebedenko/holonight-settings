// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings

ColumnLayout {
    id: root

    required property LabwcTitlebarModel model
    readonly property var names: ({
        icon: qsTr("Application icon"), menu: qsTr("Window menu"),
        shade: qsTr("Roll Up/Down"), iconify: qsTr("Minimize"),
        max: qsTr("Maximize"), close: qsTr("Close"), desk: qsTr("All workspaces")
    })
    readonly property var glyphs: ({
        icon: "▣", menu: "☰", shade: "⌃", iconify: "−", max: "□", close: "×", desk: "◎"
    })
    spacing: 10
    Component.onCompleted: model?.refresh()

    HnSurfaceFrame {
        Layout.fillWidth: true
        implicitHeight: preview.implicitHeight + 24
        surfaceRole: HnSurfaceRole.Control
        visible: !!root.model?.path

        RowLayout {
            id: preview
            anchors.fill: parent
            anchors.margins: 12
            spacing: 12

            Repeater {
                model: root.model?.left ?? []
                delegate: PreviewIcon {}
            }
            HnLabel {
                Layout.fillWidth: true
                rawText: qsTr("Window title")
                elide: Text.ElideRight
            }
            Repeater {
                model: root.model?.right ?? []
                delegate: PreviewIcon {}
            }
        }
    }

    component PreviewIcon: HnLabel {
        required property string modelData
        objectName: "titlebarPreview-" + modelData
        rawText: root.glyphs[modelData]
        Accessible.name: root.names[modelData]
    }

    component EditorButton: Controls.Button {
        hoverEnabled: true
        activeFocusOnTab: true
        Controls.ToolTip.text: Accessible.name
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.delay: 400
    }

    component Side: ColumnLayout {
        id: side
        required property bool onRight
        readonly property var buttons: (onRight ? root.model?.right : root.model?.left) ?? []
        Layout.fillWidth: true
        visible: !!root.model?.path
        enabled: root.model?.editable ?? false

        HnLabel {
            rawText: side.onRight ? qsTr("Right buttons") : qsTr("Left buttons")
        }

        DropArea {
            Layout.fillWidth: true
            implicitHeight: row.implicitHeight
            keys: ["titlebar-button"]
            onDropped: drop => {
                const id = drop.source.objectName
                let index = -1
                for (let i = 0; i < items.count; ++i) {
                    const target = items.itemAt(i)
                    if (drop.x < target.x + target.width) {
                        index = i
                        break
                    }
                }
                drop.accept()
                Qt.callLater(() => root.model.place(id, side.onRight, index))
            }

            Row {
                id: row
                spacing: 6

                Repeater {
                    id: items
                    model: side.buttons
                    delegate: EditorButton {
                        id: button
                        required property string modelData
                        required property int index
                        objectName: "titlebarButton-" + modelData
                        text: root.glyphs[modelData]
                        Accessible.name: qsTr("%1 — move or remove").arg(root.names[modelData])
                        horizontalPadding: 4
                        width: Math.max(height, implicitContentWidth + 8)
                        onClicked: actions.popup()
                        Keys.onDeletePressed: root.model.remove(modelData)

                        DragHandler {
                            id: handle
                            target: ghost
                            onActiveChanged: {
                                if (active) {
                                    ghost.Drag.active = true
                                } else {
                                    ghost.Drag.drop()
                                    ghost.x = ghost.y = 0
                                }
                            }
                        }
                        HnLabel {
                            id: ghost
                            objectName: button.modelData
                            rawText: button.text
                            visible: handle.active
                            width: button.width
                            height: button.height
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            Drag.keys: ["titlebar-button"]
                            Drag.hotSpot.x: width / 2
                            Drag.hotSpot.y: height / 2
                        }
                        Controls.Menu {
                            id: actions
                            Controls.MenuItem {
                                text: qsTr("Move left")
                                enabled: button.index > 0
                                onTriggered: root.model.place(button.modelData, side.onRight, button.index - 1)
                            }
                            Controls.MenuItem {
                                text: qsTr("Move right")
                                enabled: button.index + 1 < side.buttons.length
                                onTriggered: root.model.place(button.modelData, side.onRight, button.index + 1)
                            }
                            Controls.MenuItem {
                                text: side.onRight ? qsTr("Transfer to left") : qsTr("Transfer to right")
                                onTriggered: root.model.place(button.modelData, !side.onRight)
                            }
                            Controls.MenuItem {
                                text: qsTr("Remove")
                                onTriggered: root.model.remove(button.modelData)
                            }
                        }
                    }
                }
                EditorButton {
                    objectName: side.onRight ? "titlebarAddRight" : "titlebarAddLeft"
                    width: side.buttons.length ? height : implicitWidth
                    horizontalPadding: side.buttons.length ? 4 : 12
                    text: side.buttons.length ? "+" : qsTr("+ Add button")
                    Accessible.name: side.onRight ? qsTr("Add right button") : qsTr("Add left button")
                    enabled: !!root.model?.available.length
                    onClicked: choices.popup()

                    Controls.Menu {
                        id: choices
                        Instantiator {
                            model: root.model?.available ?? []
                            delegate: Controls.MenuItem {
                                required property string modelData
                                text: root.names[modelData]
                                onTriggered: root.model.place(modelData, side.onRight)
                            }
                            onObjectAdded: (index, object) => choices.insertItem(index, object)
                            onObjectRemoved: (index, object) => choices.removeItem(object)
                        }
                    }
                }
            }
        }
    }

    Side { onRight: false }
    Side { onRight: true }

    HnLabel {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: rawText.length > 0
        rawText: root.model?.loading ? qsTr("Loading titlebar…") : root.model?.error ?? ""
    }
    HnLabel {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: !!root.model?.path && !root.model.editable && !root.model.loading && !root.model.conflict
        rawText: qsTr("Read-only configuration. Copy %1 to labwc/rc.xml in your personal XDG configuration directory (usually ~/.config), then log in again.").arg(root.model?.path ?? "")
    }
}
