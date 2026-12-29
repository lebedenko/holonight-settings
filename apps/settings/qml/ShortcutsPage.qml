// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings
import "ShortcutFormat.js" as ShortcutFormat

Item {
    id: root
    required property ShortcutEditModel editor
    required property QtObject expansion
    readonly property var actions: editor.rows
    readonly property string query: search.text.trim().toLowerCase()
    readonly property var results: {
        const eligible = actions.filter(row => {
            const included = [true, row.keys.length > 0, !row.keys.length, row.overridden, row.conflicting, row.removable];
            return included[filter.currentIndex];
        });
        if (!query)
            return {filtering: filter.currentIndex !== 0, rows: eligible};

        const exact = eligible.filter(row =>
            [row.name, row.category, row.action, ...row.keys, ShortcutFormat.format(row.keys, false),
             ShortcutFormat.format(row.keys.map(ShortcutFormat.gridCombination), false)]
                .join(" ").toLowerCase().includes(query));
        if (exact.length)
            return {filtering: true, rows: exact};

        const candidates = eligible.map(row => ({
            row,
            displayed: row.keys.map(key => ShortcutFormat.format([ShortcutFormat.gridCombination(key)], false))
        }));
        return {filtering: true, rows: editor.fuzzySearch(query, candidates)};
    }

    function confirmReset(): void { dialogs.confirmReset(); }
    Component.onCompleted: editor.load()
    Component.onDestruction: editor.stop()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 12

        HnSurfaceFrame {
            Layout.fillWidth: true
            implicitHeight: Math.min(info.implicitHeight + 24, root.height * 0.44)
            surfaceRole: HnSurfaceRole.Card
            fillColor: HoloniightPalette.surfaceRaised
            borderColor: HoloniightPalette.borderPassive
            Controls.ScrollView {
                id: details
                anchors.fill: parent
                anchors.margins: 12
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    id: info
                    width: details.availableWidth
                    spacing: 4
                    RowLayout {
                        ColumnLayout {
                            spacing: 2
                            HnLabel {
                                role: HnTypographyRole.Subheading
                                rawText: qsTr("Manage shortcuts")
                            }
                            HnLabel {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                rawText: qsTr("Use a shared shortcut profile across desktop sessions.")
                            }
                        }
                        Controls.Switch {
                            objectName: "manageShortcuts"
                            Accessible.name: qsTr("Manage shortcuts")
                            checked: root.editor.managed
                            onClicked: root.editor.managed = checked
                        }
                    }
                    HnLabel {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: HoloniightPalette.warning
                        rawText: qsTr("Saving with management on replaces personal keybindings on HoloNight Desktop and labwc.")
                    }
                    Controls.ToolButton {
                        id: about
                        checkable: true
                        text: (checked ? "▾  " : "▸  ") + qsTr("About shortcut management")
                    }
                    HnLabel {
                        visible: about.checked
                        Layout.fillWidth: true
                        rawText: qsTr("This list shows native defaults and your assignments. Personal shortcuts may differ. Turn management off and save to restore them.")
                        wrapMode: Text.Wrap
                    }
                    HnLabel {
                        Layout.fillWidth: true
                        rawText: root.editor.status
                        visible: rawText.length > 0
                        wrapMode: Text.Wrap
                        color: HoloniightPalette.textSecondary
                    }
                }
            }
        }
        RowLayout {
            spacing: 10
            HnSearchField {
                id: search
                objectName: "shortcutSearch"
                Layout.fillWidth: true
                placeholderText: qsTr("Search actions or key combinations")
                KeyNavigation.down: list
            }
            Controls.ComboBox {
                id: filter
                objectName: "shortcutFilter"
                Accessible.name: qsTr("Filter shortcuts")
                model: [qsTr("All"), qsTr("Assigned"), qsTr("Unassigned"), qsTr("Modified"), qsTr("Conflicting"), qsTr("Custom")]
                implicitContentWidthPolicy: Controls.ComboBox.WidestText
            }
            Controls.Button {
                id: add
                objectName: "createShortcut"
                text: qsTr("Add shortcut")
                highlighted: true
                enabled: root.editor.managed
                contentItem: RowLayout {
                    spacing: 4
                    Controls.Label {
                        id: addLabel
                        text: add.text
                        font: add.font
                        color: add.icon.color.a ? add.icon.color : add.palette.buttonText
                    }
                    HnIcon {
                        source: "qrc:/HolonightSettings/settings-navigation/chevron.svg"
                        rotation: 90
                        size: 16
                        normalColor: addLabel.color
                    }
                }
                onClicked: choices.showAt(add, null)
                ShortcutMenu {
                    objectName: "shortcutChoices"
                    id: choices
                    Controls.MenuItem {
                        text: qsTr("Launch application")
                        onTriggered: dialogs.pickApplication()
                    }
                    Controls.MenuItem {
                        text: qsTr("Run custom command")
                        onTriggered: dialogs.createCommand()
                    }
                }
            }
        }
        ShortcutList {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            results: root.results
            expansion: root.expansion
            editor: root.editor
            onEdit: row => dialogs.editRow(row)
        }
    }
    ShortcutDialogs {
        id: dialogs
        editor: root.editor
        onReturnToList: action => list.restore(action)
    }
}
