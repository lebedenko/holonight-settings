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
    required property var results
    required property var expansion
    signal edit(var row)
    spacing: 0
    readonly property int actionsWidth: editor.managed ? 36 : 0
    readonly property int trailingGap: editor.managed ? 8 : 0

    ListModel {
        id: entries
        dynamicRoles: true
        property var unfilteredRows: null
    }

    function populate(): void {
        const previous = entries.unfilteredRows;
        entries.unfilteredRows = results.filtering ? null : results.rows;
        if (!results.filtering && previous && previous.length === results.rows.length &&
                results.rows.every((row, i) => row.action === previous[i].action &&
                    row.category === previous[i].category)) {
            // Keep the view anchored while refreshing assignments and conflict indicators.
            const byAction = new Map(results.rows.map(row => [row.action, row]));
            for (let i = 0; i < entries.count; ++i) {
                const record = entries.get(i).record;
                if (!record.group)
                    entries.setProperty(i, "record", byAction.get(record.action));
            }
            return;
        }
        entries.clear();
        for (const category of new Set(results.rows.map(row => row.category))) {
            const members = results.rows.filter(row => row.category === category);
            const group = members[0].action.split(".")[0];
            const opened = results.filtering || !!expansion.groups[group];
            entries.append({record: {group, name: category, opened, count: members.length}});
            if (opened)
                entries.append(members.map(record => ({record})));
        }
        view.forceLayout();
    }
    Component.onCompleted: populate()
    onResultsChanged: if (results && expansion) populate()

    function restore(action: string): void {
        for (let i = 0; i < entries.count; ++i) {
            if (entries.get(i).record.action === action) {
                view.currentIndex = i;
                break;
            }
        }
        view.forceActiveFocus(Qt.ShortcutFocusReason);
    }
    function activate(index: int): void {
        if (index < 0 || index >= entries.count)
            return;
        const row = entries.get(index).record;
        if (!row.group) {
            if (editor.managed)
                edit(row);
            return;
        }
        if (results.filtering)
            return;
        const opened = !row.opened;
        expansion.groups = Object.assign({}, expansion.groups, { [row.group]: opened });
        entries.setProperty(index, "record", Object.assign({}, row, {opened}));
        if (opened)
            entries.insert(index + 1, results.rows.filter(item => item.category === row.name).map(record => ({record})));
        else
            entries.remove(index + 1, row.count);
        view.forceLayout();
    }
    function context(item: var, pointer: var): void {
        if (!item || item.heading || !editor.managed)
            return;
        view.currentIndex = item.index;
        contextMenu.row = item.record;
        contextMenu.showAt(item.actionsButton, pointer);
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
            objectName: "shortcutHeading"
            anchors.right: parent.right
            anchors.rightMargin: 16 + root.actionsWidth + root.trailingGap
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
        model: entries
        highlightMoveDuration: 0
        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        Keys.onPressed: event => {
            if ((event.key === Qt.Key_Menu && !event.modifiers) ||
                    (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier)) {
                root.context(currentItem, null);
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
            required property var record
            required property int index
            readonly property bool heading: !!record.group
            objectName: heading ? "shortcutGroup-" + record.group : "shortcutRow-" + record.action
            property Item actionsButton
            width: view.width
            leftInset: heading ? 0 : 40
            topInset: 2
            bottomInset: 2 + separator.height
            height: Math.max(heading ? 44 : 38, implicitHeight)
            leftPadding: heading ? 8 : 44
            rightPadding: 16
            verticalPadding: 4
            focusPolicy: Qt.NoFocus
            currentItemSelects: false
            keyboardCursor: ListView.isCurrentItem && view.activeFocus && view.HnInputInteraction.keyboardInput
            Accessible.name: heading ? record.name + " (" + record.count + ")" : record.name
            Accessible.description: heading ? (record.opened ? qsTr("Expanded") : qsTr("Collapsed"))
                : (record.keys.length ? ShortcutFormat.format(record.keys, true) : qsTr("Not assigned")) + " " + record.issue
            onClicked: {
                view.currentIndex = index;
                view.forceActiveFocus(Qt.MouseFocusReason);
                if (heading)
                    root.activate(index);
            }
            onDoubleClicked: if (!heading) root.activate(index)
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: point => root.context(entry, point.scenePosition)
            }
            contentItem: Loader {
                sourceComponent: entry.heading ? category : action
            }
            HnSeparator {
                id: separator
                objectName: "shortcutSeparator"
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
                        rotation: entry.record.opened ? 90 : 0
                        size: 16
                    }
                    HnIcon {
                        readonly property var icons: ({shell: "launcher", app: "integrations", window: "computer", workspace: "workspaces"})
                        source: "qrc:/HolonightSettings/settings-navigation/" + (icons[entry.record.group] ?? "advanced") + ".svg"
                        size: 18
                    }
                    HnLabel {
                        rawText: entry.record.name
                        font.bold: true
                    }
                    HnLabel {
                        objectName: "shortcutCount"
                        Layout.leftMargin: -6
                        rawText: "(" + entry.record.count + ")"
                        color: HoloniightPalette.textSecondary
                    }
                    Item { Layout.fillWidth: true }
                }
            }
            Component {
                id: action
                RowLayout {
                    spacing: 0
                    ColumnLayout {
                        id: description
                        Layout.fillWidth: true
                        Layout.minimumWidth: 140
                        Layout.rightMargin: 12
                        spacing: 2
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            rawText: entry.record.name
                        }
                        HnLabel {
                            objectName: "shortcutIssue-" + entry.record.action
                            Layout.fillWidth: true
                            visible: !!rawText
                            rawText: entry.record.issue
                            color: entry.record.conflicting ? HoloniightPalette.warning : HoloniightPalette.textSecondary
                            wrapMode: Text.Wrap
                        }
                    }
                    Item {
                        readonly property real available: entry.availableWidth - description.Layout.minimumWidth
                            - description.Layout.rightMargin - root.actionsWidth - root.trailingGap
                        Layout.preferredWidth: Math.max(0, Math.min(keys.preferredWidth, available))
                        Layout.minimumWidth: 0
                        Layout.rightMargin: root.trailingGap
                        implicitHeight: keys.implicitHeight
                        ShortcutKeys {
                            id: keys
                            width: parent.width
                            grid: true
                            objectName: "shortcutLabel-" + entry.record.action
                            combinations: entry.record.keys
                        }
                        Controls.AbstractButton {
                            objectName: "editShortcut-" + entry.record.action
                            hoverEnabled: false
                            anchors.fill: parent
                            focusPolicy: Qt.NoFocus
                            enabled: root.editor.managed
                            Accessible.name: qsTr("Edit %1").arg(entry.record.name)
                            onClicked: {
                                view.currentIndex = entry.index;
                                root.activate(entry.index);
                            }
                        }
                    }
                    Controls.ToolButton {
                        Component.onCompleted: entry.actionsButton = this
                        objectName: "shortcutActions-" + entry.record.action
                        Layout.preferredWidth: root.actionsWidth
                        visible: root.editor.managed
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 30
                        text: "⋯"
                        Accessible.name: qsTr("Actions for %1").arg(entry.record.name)
                        onClicked: root.context(entry, null)
                    }
                }
            }
        }
    }
    ShortcutMenu {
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
