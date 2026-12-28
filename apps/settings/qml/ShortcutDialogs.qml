// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings

Item {
    id: root
    required property ShortcutEditModel editor
    property var selected: ({})
    signal returnToList(string action)

    function editRow(row: var): void {
        selected = row;
        edit.open();
    }
    function confirmReset(): void { reset.open(); }
    function pickApplication(): void { apps.open(); }
    function createCommand(): void { command.openFor("", "", ""); }

    Connections {
        target: root.editor
        function onActionReady(id: string): void {
            const row = root.editor.rows.find(item => item.action === id);
            if (row && (apps.visible || command.visible)) {
                apps.close();
                command.close();
                root.editRow(row);
            }
        }
    }

    ShortcutSheet {
        id: edit
        objectName: "shortcutEditor"
        title: qsTr("Edit shortcut")
        dismissText: qsTr("Close")
        onClosed: {
            if (!recorder.visible && !command.visible)
                root.returnToList(root.selected.action);
        }
        HnLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.bold: true
            rawText: root.selected.name ?? ""
        }
        HnLabel {
            color: HoloniightPalette.textSecondary
            rawText: root.selected.category ?? ""
        }
        HnSeparator { Layout.fillWidth: true }
        HnLabel {
            visible: !root.selected.keys?.length
            rawText: root.selected.overridden && !root.selected.removable ? qsTr("Disabled")
                : root.selected.removable ? qsTr("Not assigned") : qsTr("No default shortcut")
        }
        Repeater {
            model: root.selected.keys ?? []
            delegate: RowLayout {
                id: alternative
                required property string modelData
                Layout.fillWidth: true
                ShortcutKeys {
                    Layout.fillWidth: true
                    objectName: "shortcutAlternative-" + alternative.modelData
                    combinations: [alternative.modelData]
                }
                Controls.Button {
                    text: qsTr("Replace")
                    onClicked: recorder.begin(alternative.modelData)
                }
                Controls.Button {
                    text: qsTr("Remove")
                    onClicked: {
                        root.editor.remove(root.selected.action, alternative.modelData);
                        edit.close();
                    }
                }
            }
        }
        RowLayout {
            visible: !root.selected.removable
            HnLabel { rawText: qsTr("Default shortcut") }
            ShortcutKeys {
                Layout.fillWidth: true
                combinations: root.selected.defaults ?? []
            }
        }
        HnSeparator { Layout.fillWidth: true }
        footerActions: Controls.Button {
            objectName: "addShortcut"
            text: qsTr("Add shortcut")
            highlighted: true
            onClicked: recorder.begin("")
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Controls.Button {
                visible: !!root.selected.line
                text: qsTr("Edit command")
                onClicked: {
                    command.openFor(root.selected.action, root.selected.name, root.selected.line);
                    edit.close();
                }
            }
            Controls.Button {
                text: qsTr("Clear")
                enabled: !!root.selected.keys?.length
                onClicked: {
                    root.editor.remove(root.selected.action, "");
                    edit.close();
                }
            }
            Controls.Button {
                text: root.selected.removable ? qsTr("Remove action") : qsTr("Restore defaults")
                enabled: !!root.selected.overridden
                onClicked: {
                    root.editor.reset(root.selected.action);
                    edit.close();
                }
            }
        }
    }

    ShortcutRecording {
        id: recorder
        editor: root.editor
        action: root.selected
        onAboutToShow: edit.close()
        onClosed: root.returnToList(root.selected.action)
    }

    ShortcutSheet {
        id: command
        objectName: "shortcutCommand"
        property string action
        title: qsTr("Custom command")
        function openFor(id: string, label: string, line: string): void {
            action = id;
            name.text = label;
            program.text = line;
            problem.rawText = "";
            open();
        }
        onOpened: name.forceActiveFocus()
        HnLabel { rawText: qsTr("Display name") }
        Controls.TextField {
            id: name
            objectName: "shortcutCommandName"
            Layout.fillWidth: true
            onTextEdited: problem.rawText = ""
            Accessible.name: qsTr("Display name")
        }
        HnLabel { rawText: qsTr("Command") }
        Controls.TextField {
            id: program
            objectName: "shortcutCommandLine"
            Layout.fillWidth: true
            onTextEdited: problem.rawText = ""
            Accessible.name: qsTr("Command")
            placeholderText: qsTr("Program and quoted arguments")
        }
        HnLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            rawText: qsTr("Use sh -c 'command1 | command2' for shell expressions.")
        }
        HnLabel {
            id: problem
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            visible: !!rawText
            color: HoloniightPalette.warning
        }
        footerActions: Controls.Button {
            objectName: "shortcutCommandNext"
            text: command.action ? qsTr("Update command") : qsTr("Add and choose shortcut")
            highlighted: true
            onClicked: problem.rawText = root.editor.command(command.action, name.text, program.text)
        }
    }

    ShortcutSheet {
        id: apps
        objectName: "shortcutApplications"
        title: qsTr("Launch application")
        onOpened: {
            filter.clear();
            filter.forceActiveFocus();
        }
        HnSearchField {
            id: filter
            objectName: "applicationSearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search installed applications")
            KeyNavigation.down: results
            onAccepted: results.choose()
        }
        ListView {
            id: results
            objectName: "shortcutApplicationsList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(320, (root.Window.window?.height ?? 800) * 0.45)
            clip: true
            model: root.editor.applications.filter(app => (app.name + " " + app.id).toLowerCase().includes(filter.text.trim().toLowerCase()))
            onModelChanged: currentIndex = count ? 0 : -1
            function choose(): void {
                if (currentIndex >= 0)
                    root.editor.addApplication(model[currentIndex].id);
            }
            Keys.onReturnPressed: choose()
            Keys.onEnterPressed: choose()
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: HnListDelegate {
                id: appRow
                required property var modelData
                width: results.width
                text: modelData.name
                subtitle: modelData.id
                currentItemSelects: false
                keyboardCursor: ListView.isCurrentItem && results.activeFocus
                onClicked: root.editor.addApplication(appRow.modelData.id)
            }
            HnLabel {
                visible: !results.count
                anchors.centerIn: parent
                rawText: root.editor.applications.length ? qsTr("No matching applications") : qsTr("No applications found")
            }
        }
    }
    ShortcutSheet {
        id: reset
        objectName: "shortcutReset"
        title: qsTr("Reset shortcut profile?")
        footerActions: Controls.Button {
            objectName: "confirmShortcutReset"
            text: qsTr("Reset")
            highlighted: true
            onClicked: {
                root.editor.reset("");
                reset.close();
            }
        }
        HnLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            rawText: qsTr("Reset restores native defaults and removes all assignments, disabled overrides, custom commands, added applications and replacement approvals. Management stays on. Save to apply these changes.")
        }
    }
}
