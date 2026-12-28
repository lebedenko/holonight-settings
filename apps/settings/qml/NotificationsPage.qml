// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import HolonightSettings
import Holonight.Core
import Holonight.Controls
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls

Controls.ScrollView {
    id: root
    padding: 24
    contentWidth: availableWidth
    readonly property var rules: client.snapshot.rules ?? []

    NotificationSettingsClient { id: client }

    ColumnLayout {
        width: root.availableWidth
        spacing: 12

        RowLayout {
            visible: client.error.length > 0
            Layout.fillWidth: true
            HnLabel {
                objectName: "notificationError"
                Layout.fillWidth: true
                rawText: client.error
                wrapMode: Text.Wrap
                color: HoloniightPalette.error
            }
            Controls.Button {
                visible: !client.snapshot.rules
                text: qsTr("Retry")
                onClicked: client.refresh()
            }
        }

        HnLabel {
            objectName: "notificationConflict"
            Layout.fillWidth: true
            visible: client.snapshot.daemonConflict ?? false
            rawText: qsTr("Notification daemon conflict: %1\nStop this service to enable HoloNight notifications.")
                .arg(client.snapshot.daemonConflictOwner || qsTr("unknown"))
            color: HoloniightPalette.warning
            wrapMode: Text.Wrap
        }

        HnSectionHeader {
            visible: !!client.snapshot.rules
            titleText: qsTr("App Notifications")
            sizeRole: HnControlSize.Compact
            isCategoryMode: true
            showPrefix: true
            dividerVisible: false
            Layout.fillWidth: true
        }

        HnEmptyState {
            objectName: "notificationEmptyState"
            visible: !!client.snapshot.rules && root.rules.length === 0
            titleText: qsTr("No apps seen yet")
            Layout.fillWidth: true
        }

        Repeater {
            // Keep focus on the same control when Shell updates a rule.
            model: root.rules.length
            delegate: HnSettingsRow {
                id: row
                required property int index
                readonly property var rule: root.rules[index]
                objectName: "notificationRuleRow"
                Layout.fillWidth: true
                stacked: width < 420
                titleText: rule?.displayName ?? ""
                leadingContent: Item {
                    implicitWidth: 24
                    implicitHeight: 24

                    HnIcon {
                        id: artwork
                        readonly property string appIcon: row.rule?.displayIcon ?? ""
                        readonly property bool localFile: appIcon.startsWith("/") || appIcon.startsWith("file:///")
                        readonly property list<string> candidates: appIcon && !/[/:]/.test(appIcon)
                            ? [appIcon, "application-x-executable"] : ["application-x-executable"]
                        source: localFile ? (appIcon.startsWith("/") ? "file://" + appIcon : appIcon) : ""
                        function resolveName(revision: int): string {
                            return HnIconProvider.resolve(candidates, size, Screen.devicePixelRatio)
                        }
                        name: localFile ? "" : resolveName(HnIconProvider.themeRevision)
                        rendering: HnIcon.Original
                        size: 24
                    }
                    HnIcon {
                        visible: artwork.hasError || (!artwork.localFile && !artwork.name)
                        source: "qrc:/HolonightSettings/settings-navigation/notifications.svg"
                        size: 24
                    }
                }
                control: RowLayout {
                    spacing: 8
                    Controls.Switch {
                        objectName: "notificationRuleEnabled"
                        Accessible.name: row.titleText
                        checked: row.rule?.enabled ?? false
                        onToggled: client.setEnabled(row.rule.appName, checked)
                    }
                    HnIconComboBox {
                        objectName: "notificationUrgencyCombo"
                        Accessible.name: qsTr("Urgency filter for %1").arg(row.titleText)
                        implicitWidth: 180
                        model: [qsTr("All"), qsTr("Block Low"), qsTr("Block Normal"), qsTr("Block Low+Normal")]
                        enabled: row.rule?.enabled ?? false
                        currentIndex: row.rule?.urgencyFilter ?? 0
                        onActivated: index => client.setUrgencyFilter(row.rule.appName, index)
                    }
                }
            }
        }
    }
}
