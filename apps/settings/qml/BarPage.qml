pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

import HolonightSettings

Flickable {
    id: root
    property var openWeather

    required property SettingsSessionContext sessionContext
    required property ShellSettingsEditModel editModel

    readonly property real rowHorizontalPadding: 16
    readonly property real inlineControlWidth: Math.max(180, Math.min(420, (width - 80) * 0.55))

    contentHeight: barContent.implicitHeight
    contentWidth: width
    clip: true

    component SectionGroup: ColumnLayout {
        property alias label: sectionHeader.titleText
        property alias headerObjectName: sectionHeader.objectName
        property alias frameObjectName: sectionFrame.objectName
        default property alias content: sectionRows.data
        spacing: 8

        HnSectionHeader {
            id: sectionHeader

            objectName: "barSectionHeader"
            sizeRole: HnControlSize.Compact
            isCategoryMode: true
            showPrefix: true
            dividerVisible: false
            Layout.fillWidth: true
        }

        HnSurfaceFrame {
            id: sectionFrame

            surfaceRole: HnSurfaceRole.Card
            implicitHeight: sectionRows.implicitHeight + normalizedBorderWidth * 2
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight

            ColumnLayout {
                id: sectionRows

                anchors.fill: parent
                anchors.margins: sectionFrame.normalizedBorderWidth
                spacing: 0
            }
        }
    }

    Item {
        id: barContent

        width: root.width
        implicitHeight: content.implicitHeight + 48

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 24
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            spacing: 20

            OverridePanel {
                Layout.fillWidth: true
                document: root.editModel.document
                group: "bar"
                sessionContext: root.sessionContext
                objectName: "barOverrides"
            }

            SectionGroup {
                id: sections
                label: qsTr("Sections")
                frameObjectName: "sectionsFrame"
                Layout.fillWidth: true

                readonly property var entries: ({
                    logo: [qsTr("Logo"), "", "logoEnabled"],
                    workspaces: [qsTr("Workspaces"), qsTr("Shown when workspace information is available."), "workspacesEnabled"],
                    taskbar: [qsTr("Taskbar"), qsTr("Shown on labwc when window listing is available."), "taskbarEnabled"],
                    active_window: [qsTr("Active window"), qsTr("Shown when the compositor provides window information."), "activeWindowEnabled"],
                    spacer: [qsTr("Spacer"), qsTr("Fills unused space when the selected section is unavailable."), ""],
                    player: [qsTr("Player"), qsTr("Shown for an active or paused player."), "playerEnabled"],
                    weather: [qsTr("Weather"), qsTr("Shown when weather data is available."), "weatherShowInBar"],
                    statuses: [qsTr("Statuses"), "", "statusesEnabled"],
                    systemtray: [qsTr("System tray"), qsTr("Shown when there are tray items to display."), "systemTrayEnabled"],
                    clock: [qsTr("Clock"), "", "clockEnabled"]
                })
                readonly property bool hasTaskbar: root.sessionContext.isApplicable("taskbarEnabled")
                readonly property var keys: root.editModel.barOrder.filter(key => hasTaskbar || key !== "taskbar")
                property int targetIndex: -1

                function move(from: int, to: int) {
                    if (from === to || to < 0 || to >= keys.length)
                        return
                    const moved = keys.slice()
                    moved.splice(to, 0, moved.splice(from, 1)[0])
                    // Preserve the labwc slot when editing from another compositor.
                    root.editModel.barOrder = root.editModel.barOrder.map(key =>
                        key === "taskbar" && !hasTaskbar ? key : moved.shift())
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: root.rowHorizontalPadding
                    HnLabel { rawText: qsTr("Order"); Layout.fillWidth: true }
                    HnLabel { rawText: qsTr("Fill width"); Layout.preferredWidth: 84; horizontalAlignment: Text.AlignHCenter }
                    HnLabel { rawText: qsTr("Enabled"); Layout.preferredWidth: 84; horizontalAlignment: Text.AlignHCenter }
                }

                Repeater {
                    id: rows
                    model: root.editModel.barOrder.length
                    delegate: RowLayout {
                        id: row
                        required property int index
                        readonly property string key: sections.keys[index] ?? "taskbar"
                        readonly property var entry: sections.entries[key]
                        visible: index < sections.keys.length
                        objectName: "barRow-" + key
                        Layout.fillWidth: true
                        Layout.leftMargin: root.rowHorizontalPadding
                        Layout.rightMargin: root.rowHorizontalPadding
                        Layout.topMargin: 6
                        Layout.bottomMargin: 6
                        spacing: 4

                        HnLabel {
                            rawText: sections.targetIndex === row.index ? "➜" : "⠿"
                            Layout.preferredWidth: 24
                            Layout.fillHeight: true
                            verticalAlignment: Text.AlignVCenter
                            MouseArea {
                                objectName: "barDrag-" + row.key
                                anchors.fill: parent
                                preventStealing: true
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPositionChanged: mouse => {
                                    for (let i = 0; i < sections.keys.length; ++i) {
                                        const item = rows.itemAt(i)
                                        if (mapToItem(item, mouse.x, mouse.y).y <= item.height + 6) {
                                            sections.targetIndex = i
                                            return
                                        }
                                    }
                                    sections.targetIndex = sections.keys.length - 1
                                }
                                onCanceled: sections.targetIndex = -1
                                onReleased: {
                                    sections.move(row.index, sections.targetIndex)
                                    sections.targetIndex = -1
                                }
                            }
                        }
                        Controls.Button {
                            objectName: "barUp-" + row.key
                            text: "↑"
                            Accessible.name: qsTr("Move %1 up").arg(row.entry[0])
                            enabled: row.index > 0
                            Layout.preferredWidth: 36
                            onClicked: sections.move(row.index, row.index - 1)
                        }
                        Controls.Button {
                            objectName: "barDown-" + row.key
                            text: "↓"
                            Accessible.name: qsTr("Move %1 down").arg(row.entry[0])
                            enabled: row.index < sections.keys.length - 1
                            Layout.preferredWidth: 36
                            onClicked: sections.move(row.index, row.index + 1)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            HnLabel { rawText: row.entry[0]; Layout.fillWidth: true }
                            HnLabel {
                                visible: row.entry[1] !== ""
                                rawText: row.entry[1]
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                opacity: 0.75
                            }
                            Controls.Button {
                                visible: row.key === "weather"
                                flat: true
                                objectName: row.key === "weather" ? "configureBarWeather" : ""
                                text: qsTr("Configure weather")
                                onClicked: root.openWeather()
                            }
                        }
                        Item {
                            Layout.preferredWidth: 84
                            implicitHeight: fillRadio.implicitHeight
                            Controls.RadioButton {
                                id: fillRadio
                                objectName: "barFill-" + row.key
                                anchors.centerIn: parent
                                visible: root.editModel.fillTargets.includes(row.key)
                                Accessible.name: qsTr("Fill width with %1").arg(row.entry[0])
                                checked: root.editModel.barFillWidth === row.key
                                onClicked: root.editModel.barFillWidth = row.key
                            }
                        }
                        Item {
                            Layout.preferredWidth: 84
                            implicitHeight: toggle.implicitHeight
                            Controls.Switch {
                                id: toggle
                                objectName: row.entry[2] + "Switch"
                                anchors.centerIn: parent
                                visible: row.key !== "spacer"
                                Accessible.name: row.entry[0]
                                checked: visible && root.editModel[row.entry[2]]
                                onToggled: root.editModel[row.entry[2]] = checked
                            }
                            HnLabel {
                                anchors.centerIn: parent
                                visible: row.key === "spacer"
                                rawText: qsTr("Automatic")
                            }
                        }
                    }
                }
                Controls.Button {
                    objectName: "resetBarLayout"
                    text: qsTr("Reset layout")
                    Layout.margins: root.rowHorizontalPadding
                    onClicked: root.editModel.resetBarLayout()
                }
            }

            SectionGroup {
                frameObjectName: "generalSectionFrame"
                label: qsTr("General")
                Layout.fillWidth: true

                HnSettingsRow {
                    id: workspaceCountRow

                    visible: root.sessionContext.isApplicable("workspaceCount")
                    objectName: "workspaceCountRow"
                    titleText: qsTr("Visible workspace count")
                    descriptionText: qsTr("Maximum number of workspace labels shown in the bar.")
                    sizeRole: HnControlSize.Hero
                    stacked: false
                    dividerVisible: true
                    contentHorizontalPadding: root.rowHorizontalPadding
                    Layout.fillWidth: true

                    control: Component {
                        RowLayout {
                            objectName: "workspaceCountControls"
                            implicitWidth: root.inlineControlWidth
                            spacing: 8

                            Controls.Slider {
                                objectName: "workspaceCountSlider"
                                from: root.editModel.document.metadata("workspaceCount").minimum
                                to: root.editModel.document.metadata("workspaceCount").maximum
                                stepSize: 1
                                value: root.editModel.workspaceCount
                                onMoved: root.editModel.workspaceCount = Math.round(value)
                                activeFocusOnTab: true
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                            }

                            HnLabel {
                                objectName: "workspaceCountValue"
                                role: HnTypographyRole.Body
                                rawText: String(root.editModel.workspaceCount)
                                horizontalAlignment: Text.AlignRight
                                Layout.preferredWidth: 24
                                Layout.alignment: Qt.AlignVCenter
                            }

                        }

                    }

                }

                HnSettingsRow {
                    id: trayMaxItemsRow

                    objectName: "trayMaxItemsRow"
                    titleText: qsTr("System Tray Max Items")
                    descriptionText: qsTr("Maximum number of icons to display in the system tray")
                    sizeRole: HnControlSize.Hero
                    stacked: false
                    dividerVisible: false
                    contentHorizontalPadding: root.rowHorizontalPadding
                    Layout.fillWidth: true

                    control: Component {
                        RowLayout {
                            objectName: "trayMaxItemsControls"
                            implicitWidth: root.inlineControlWidth
                            spacing: 8

                            Controls.Slider {
                                objectName: "trayMaxItemsSlider"
                                from: root.editModel.document.metadata("trayMaxItems").minimum
                                to: root.editModel.document.metadata("trayMaxItems").maximum
                                stepSize: 1
                                value: root.editModel.trayMaxItems
                                onMoved: root.editModel.trayMaxItems = Math.round(value)
                                activeFocusOnTab: true
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                            }

                            HnLabel {
                                objectName: "trayMaxItemsValue"
                                role: HnTypographyRole.Body
                                rawText: String(root.editModel.trayMaxItems)
                                horizontalAlignment: Text.AlignRight
                                Layout.preferredWidth: 24
                                Layout.alignment: Qt.AlignVCenter
                            }

                        }

                    }

                }

            }

            SectionGroup {
                objectName: "windowManagementSection"
                visible: root.sessionContext.isApplicable("taskbarEnabled")
                frameObjectName: "taskbarSectionFrame"
                label: qsTr("Window management (labwc)")
                Layout.fillWidth: true
                HnSettingsRow {
                    visible: root.sessionContext.isApplicable("taskbarGrouped")
                    titleText: qsTr("Group by application")
                    descriptionText: qsTr("Turn off to show one button per window")
                    contentHorizontalPadding: root.rowHorizontalPadding
                    Layout.fillWidth: true
                    control: Component {
                        Controls.Switch {
                            objectName: "taskbarGroupedSwitch"
                            checked: root.editModel.taskbarGrouped
                            onToggled: root.editModel.taskbarGrouped = checked
                        }
                    }
                }
                HnSettingsRow {
                    visible: root.sessionContext.isApplicable("windowOverviewAccess")
                    titleText: qsTr("Window overview")
                    descriptionText: qsTr("Enable the overview button and optional keyboard binding")
                    contentHorizontalPadding: root.rowHorizontalPadding
                    Layout.fillWidth: true
                    control: Component {
                        Controls.Switch {
                            objectName: "windowOverviewAccessSwitch"
                            checked: root.editModel.windowOverviewAccess
                            onToggled: root.editModel.windowOverviewAccess = checked
                        }
                    }
                }
                HnSettingsRow {
                    visible: root.sessionContext.isApplicable("desktopMenuEnabled")
                    titleText: qsTr("Desktop menu")
                    descriptionText: qsTr("Let HoloNight own desktop input; disabled by default")
                    contentHorizontalPadding: root.rowHorizontalPadding
                    Layout.fillWidth: true
                    control: Component {
                        Controls.Switch {
                            objectName: "desktopMenuEnabledSwitch"
                            checked: root.editModel.desktopMenuEnabled
                            onToggled: root.editModel.desktopMenuEnabled = checked
                        }
                    }
                }
            }

        }

    }

}
