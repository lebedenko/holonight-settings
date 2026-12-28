// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings
import "ShortcutFormat.js" as ShortcutFormat

ColumnLayout {
    id: root
    required property ShortcutEditModel editor
    required property var rows
    required property bool filtering
    required property var expansion
    signal edit(var row)
    spacing: 0
    readonly property int split: Math.round(width * 0.56)
    readonly property var entries: {
        const result = [];
        for (const category of new Set(rows.map(row => row.category))) {
            const members = rows.filter(row => row.category === category);
            const group = members[0].action.split(".")[0];
            const opened = filtering || !!expansion.groups[group];
            result.push({ group, name: category, opened, count: members.length });
            if (opened)
                result.push(...members);
        }
        return result;
    }

    function restore(action: string): void {
        const index = entries.findIndex(row => row.action === action);
        if (index >= 0)
            view.currentIndex = index;
        view.forceActiveFocus(Qt.ShortcutFocusReason);
    }
    function activate(index: int): void {
        const row = entries[index];
        if (!row)
            return;
        view.currentIndex = index;
        if (row.group) {
            if (!filtering) {
                expansion.groups = Object.assign({}, expansion.groups, { [row.group]: !row.opened });
                view.currentIndex = index;
            }
        } else if (editor.managed) {
            edit(row);
        }
    }
    function context(index: int): void {
        const row = entries[index];
        if (!row || row.group || !editor.managed)
            return;
        view.currentIndex = index;
        contextMenu.row = row;
        contextMenu.popup(view.currentItem, split, view.currentItem.height);
    }
    onActiveFocusChanged: if (activeFocus && !view.activeFocus) view.forceActiveFocus(Qt.TabFocusReason)
    Item {
        Layout.fillWidth: true
        implicitHeight: actionTitle.implicitHeight + 16
        HnLabel {
            id: actionTitle
            x: 44
            anchors.verticalCenter: parent.verticalCenter
            rawText: qsTr("Action")
            font.bold: true
        }
        HnLabel {
            x: root.split
            anchors.verticalCenter: parent.verticalCenter
            rawText: qsTr("Shortcut")
            font.bold: true
        }
    }
    HnSeparator { Layout.fillWidth: true }
    HnNavigation {
        id: navigation
        objectName: "shortcutNavigation"
        active: view.activeFocus
        vimNavigation: HnInputPreferences.vimNavigation
    }
    ListView {
        id: view
        objectName: "shortcutList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        activeFocusOnTab: true
        model: root.entries
        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        Keys.onPressed: event => {
            if ((event.key === Qt.Key_Menu && !event.modifiers) ||
                    (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier)) {
                root.context(currentIndex);
                event.accepted = true;
                return;
            }
            if (!event.modifiers && [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(event.key)) {
                root.activate(currentIndex);
                event.accepted = true;
                return;
            }
            const intent = navigation.interpret(event.key, event.text, event.modifiers);
            if (!intent.consumed || !count)
                return;
            event.accepted = true;
            if (intent.command > HnNavigation.Pending && intent.command < HnNavigation.Parent)
                currentIndex = navigation.target(currentIndex, intent, count, 1, height, 40);
        }
        HnLabel {
            anchors.centerIn: parent
            visible: !view.count
            rawText: qsTr("No matching shortcuts")
        }
        delegate: HnListDelegate {
            id: entry
            required property var modelData
            required property int index
            readonly property bool heading: !!modelData.group
            objectName: heading ? "shortcutGroup-" + modelData.group : "shortcutRow-" + modelData.action
            width: view.width
            height: Math.max(heading ? 44 : 38, implicitHeight)
            leftPadding: heading ? 8 : 44
            rightPadding: 16
            verticalPadding: 4
            focusPolicy: Qt.NoFocus
            currentItemSelects: false
            keyboardCursor: ListView.isCurrentItem && view.activeFocus && view.HnInputInteraction.keyboardInput
            Accessible.name: heading ? modelData.name + " (" + modelData.count + ")" : modelData.name
            Accessible.description: heading ? (modelData.opened ? qsTr("Expanded") : qsTr("Collapsed"))
                : (modelData.keys.length ? ShortcutFormat.format(modelData.keys, true) : qsTr("Not assigned")) + " " + modelData.issue
            onClicked: {
                view.currentIndex = index;
                view.forceActiveFocus(Qt.MouseFocusReason);
                if (heading)
                    root.activate(index);
            }
            onDoubleClicked: if (!heading) root.activate(index)
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: root.context(entry.index)
            }
            contentItem: Loader {
                sourceComponent: entry.heading ? category : action
            }
            HnSeparator {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.leftMargin: entry.heading ? 0 : 40
                anchors.right: parent.right
            }
            Component {
                id: category
                RowLayout {
                    spacing: 10
                    HnIcon {
                        source: "qrc:/HolonightSettings/settings-navigation/chevron.svg"
                        rotation: entry.modelData.opened ? 90 : 0
                        size: 16
                    }
                    HnIcon {
                        readonly property var icons: ({shell: "launcher", app: "integrations", window: "computer", workspace: "workspaces"})
                        source: "qrc:/HolonightSettings/settings-navigation/" + (icons[entry.modelData.group] ?? "advanced") + ".svg"
                        size: 18
                    }
                    HnLabel {
                        rawText: entry.modelData.name
                        font.bold: true
                    }
                    HnKeyHint { text: String(entry.modelData.count) }
                    Item { Layout.fillWidth: true }
                }
            }
            Component {
                id: action
                RowLayout {
                    spacing: 12
                    ColumnLayout {
                        Layout.minimumWidth: root.split - entry.leftPadding - 12
                        Layout.maximumWidth: Layout.minimumWidth
                        spacing: 2
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            rawText: entry.modelData.name
                        }
                        HnLabel {
                            objectName: "shortcutIssue-" + entry.modelData.action
                            Layout.fillWidth: true
                            visible: !!rawText
                            rawText: entry.modelData.issue
                            color: entry.modelData.conflicting ? HoloniightPalette.warning : HoloniightPalette.textSecondary
                            wrapMode: Text.Wrap
                        }
                    }
                    Controls.AbstractButton {
                        objectName: "editShortcut-" + entry.modelData.action
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        focusPolicy: Qt.NoFocus
                        enabled: root.editor.managed
                        Accessible.name: qsTr("Edit %1").arg(entry.modelData.name)
                        padding: 0
                        implicitHeight: implicitContentHeight
                        contentItem: ShortcutKeys {
                            objectName: "shortcutLabel-" + entry.modelData.action
                            combinations: entry.modelData.keys
                        }
                        onClicked: root.activate(entry.index)
                    }
                    Controls.ToolButton {
                        visible: root.editor.managed
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 30
                        text: "⋯"
                        Accessible.name: qsTr("Actions for %1").arg(entry.modelData.name)
                        onClicked: root.context(entry.index)
                    }
                }
            }
        }
    }
    Controls.Menu {
        id: contextMenu
        objectName: "shortcutContext"
        property var row: ({})
        Controls.MenuItem {
            text: qsTr("Edit")
            onTriggered: root.edit(contextMenu.row)
        }
        Controls.MenuItem {
            text: qsTr("Clear")
            enabled: !!contextMenu.row.keys?.length
            onTriggered: {
                root.editor.remove(contextMenu.row.action, "");
                root.restore(contextMenu.row.action);
            }
        }
        Controls.MenuItem {
            text: contextMenu.row.removable ? qsTr("Remove") : qsTr("Restore defaults")
            enabled: !!contextMenu.row.overridden
            onTriggered: {
                root.editor.reset(contextMenu.row.action);
                root.restore(contextMenu.row.action);
            }
        }
    }
}
