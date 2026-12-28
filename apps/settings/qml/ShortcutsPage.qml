// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import "ShortcutFormat.js" as ShortcutFormat
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings

Item {
    id: root
    required property ShortcutEditModel editor
    property var selected: ({})
    readonly property var actions: editor.rows
    readonly property var matches: actions.filter(row =>
        [row.name, row.category, row.action, ...row.keys, ShortcutFormat.format(row.keys, false)].join(" ").toLowerCase().includes(search.text.trim().toLowerCase()))
    readonly property var categories: [...new Set(matches.map(row => row.category))]

    component ShortcutLabel: HnKeySequenceLabel {
        required property var combinations
        property string fallback
        Layout.fillWidth: true
        wrap: true
        text: combinations.length ? ShortcutFormat.format(combinations, false) : fallback
        Accessible.name: combinations.length ? ShortcutFormat.format(combinations, true) : fallback
    }

    Component.onCompleted: editor.load()
    Component.onDestruction: editor.stop()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 12
        Controls.Switch {
            objectName: "manageShortcuts"
            text: qsTr("Manage shortcuts across desktop sessions")
            checked: root.editor.managed
            onClicked: root.editor.managed = checked
        }
        HnLabel {
            Layout.fillWidth: true
            rawText: qsTr("This list previews shortcuts used when management is enabled. Your personal shortcuts may differ. On HoloNight Desktop and labwc, enabling management and saving replaces personal keybindings with native defaults and your assignments. Turn off management and save to restore them.")
            wrapMode: Text.WordWrap
        }
        HnLabel {
            Layout.fillWidth: true
            rawText: root.editor.status
            visible: rawText.length > 0
            wrapMode: Text.WordWrap
        }
        Controls.TextField {
            id: search
            objectName: "shortcutSearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search actions, applications, categories or shortcuts")
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            enabled: root.editor.managed
            Controls.Button {
                text: qsTr("Add application")
                onClicked: apps.open()
            }
            Controls.Button {
                text: qsTr("Add command")
                onClicked: command.openFor("", "", "")
            }
            Controls.Button {
                text: qsTr("Reset profile")
                onClicked: reset.open()
            }
        }
        Controls.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: scroll.availableWidth
                HnLabel {
                    visible: !root.matches.length
                    rawText: qsTr("No matching shortcuts")
                }
                Repeater {
                    model: root.categories
                    delegate: ColumnLayout {
                        id: section
                        required property string modelData
                        Layout.fillWidth: true
                        Controls.Button {
                            id: heading
                            Layout.fillWidth: true
                            checkable: true
                            checked: search.text.length > 0 || section.modelData === root.categories[0]
                            text: (checked ? "−  " : "+  ") + section.modelData
                            Accessible.name: section.modelData
                        }
                        Repeater {
                            model: heading.checked ? root.matches.filter(row => row.category === section.modelData) : []
                            delegate: ColumnLayout {
                                id: entry
                                required property var modelData
                                Layout.fillWidth: true
                                RowLayout {
                                    Layout.fillWidth: true
                                    HnLabel {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        rawText: entry.modelData.name
                                    }
                                    Controls.Button {
                                        objectName: "editShortcut-" + entry.modelData.action
                                        text: qsTr("Edit")
                                        Accessible.name: qsTr("Edit %1").arg(entry.modelData.name)
                                        enabled: root.editor.managed
                                        onClicked: {
                                            root.selected = entry.modelData;
                                            edit.open();
                                        }
                                    }
                                }
                                ShortcutLabel {
                                    objectName: "shortcutLabel-" + entry.modelData.action
                                    combinations: entry.modelData.keys
                                    fallback: entry.modelData.overridden ? qsTr("Disabled") : qsTr("No default shortcut")
                                }
                                HnLabel {
                                    Layout.fillWidth: true
                                    visible: rawText.length > 0
                                    objectName: "shortcutIssue-" + entry.modelData.action
                                    rawText: entry.modelData.issue
                                    wrapMode: Text.WordWrap
                                }
                                Controls.ToolSeparator {
                                    orientation: Qt.Horizontal
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    component Sheet: Controls.Dialog {
        modal: true
        focus: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(520, root.width)
        standardButtons: Controls.Dialog.Cancel
    }

    component ShortcutSheet: Sheet {
        // Closed popups can retain the palette from before a live scheme change.
        palette.window: root.palette.window
        palette.windowText: root.palette.windowText
        palette.button: root.palette.button
        palette.buttonText: root.palette.buttonText
        palette.base: root.palette.base
        palette.text: root.palette.text
        palette.dark: root.palette.dark
        palette.mid: root.palette.mid
    }

    ShortcutSheet {
        id: edit
        objectName: "shortcutEditor"
        title: root.selected.name ?? ""
        contentItem: ColumnLayout {
            Controls.ScrollView {
                id: alternatives
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(alternativeList.implicitHeight, root.height / 3)
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    id: alternativeList
                    width: alternatives.availableWidth
                    Repeater {
                        model: root.selected.keys ?? []
                        delegate: RowLayout {
                            id: alternative
                            required property string modelData
                            ShortcutLabel {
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
                }
            }
            Controls.Button {
                objectName: "addShortcut"
                text: qsTr("Add shortcut")
                onClicked: recorder.begin("")
            }
            Controls.Button {
                visible: !!root.selected.line
                text: qsTr("Edit command")
                onClicked: {
                    edit.close();
                    command.openFor(root.selected.action, root.selected.name, root.selected.line);
                }
            }
            Controls.Button {
                text: qsTr("Disable shortcuts")
                onClicked: {
                    root.editor.remove(root.selected.action, "");
                    edit.close();
                }
            }
            Controls.Button {
                text: root.selected.line || root.selected.action?.startsWith("app.") && !["app.files", "app.settings"].includes(root.selected.action) ? qsTr("Remove action") : qsTr("Restore defaults")
                onClicked: {
                    root.editor.reset(root.selected.action);
                    edit.close();
                }
            }
        }
    }

    ShortcutSheet {
        id: recorder
        objectName: "shortcutRecorder"
        title: qsTr("Record shortcut")
        property string previous
        property string candidate
        property string conflict
        property string error
        function manualCombination(): string {
            const parts = [];
            for (let i = 0; i < modifiers.count; ++i) {
                const button = modifiers.itemAt(i) as Controls.CheckBox;
                if (button.checked)
                    parts.push(button.text);
            }
            if (key.text)
                parts.push(key.text);
            return parts.join("+");
        }
        function begin(oldKey: string): void {
            edit.close();
            previous = oldKey;
            candidate = conflict = error = "";
            manual.checked = false;
            key.clear();
            for (let i = 0; i < modifiers.count; ++i)
                (modifiers.itemAt(i) as Controls.CheckBox).checked = false;
            open();
        }
        function assign(approve: bool): void {
            const result = root.editor.assign(root.selected.action, previous, candidate, approve);
            if (!result)
                close();
            else if (result.startsWith("replace:"))
                conflict = result.slice(8);
            else
                error = result;
        }
        onOpened: root.editor.record()
        onClosed: root.editor.stop()
        Connections {
            target: root.editor
            function onPreview(text: string): void { recorder.candidate = text; }
            function onCaptured(text: string): void { recorder.candidate = text; }
            function onCancelled(): void { recorder.close(); }
        }
        contentItem: ColumnLayout {
            HnLabel {
                rawText: qsTr("Press a combination, or Escape to cancel.")
            }
            ShortcutLabel {
                objectName: "shortcutPreview"
                combinations: [manual.checked ? recorder.manualCombination() : recorder.candidate]
            }
            Controls.CheckBox {
                id: manual
                objectName: "manualShortcut"
                text: qsTr("Choose keys manually")
                onClicked: {
                    recorder.conflict = recorder.error = recorder.candidate = "";
                    if (checked) {
                        root.editor.stop();
                        key.forceActiveFocus();
                    } else {
                        root.editor.record();
                    }
                }
            }
            RowLayout {
                visible: manual.checked
                Repeater {
                    id: modifiers
                    model: ["Super", "Ctrl", "Alt", "Shift"]
                    delegate: Controls.CheckBox {
                        required property string modelData
                        objectName: "manualModifier-" + modelData
                        text: modelData
                        onClicked: recorder.conflict = ""
                    }
                }
            }
            Controls.ComboBox {
                visible: manual.checked
                Layout.fillWidth: true
                model: [qsTr("Select a key or type its name below"), "Return", "space", "Tab", "BackSpace", "Delete", "Home", "End", "Page_Up", "Page_Down", "Left", "Right", "Up", "Down", ...Array.from({length: 24}, (_, n) => "F" + (n + 1)), ..."abcdefghijklmnopqrstuvwxyz0123456789"]
                onActivated: {
                    key.text = currentIndex > 0 ? currentText : "";
                    recorder.conflict = "";
                }
                onVisibleChanged: currentIndex = 0
            }
            Controls.TextField {
                id: key
                objectName: "manualShortcutKey"
                visible: manual.checked
                Layout.fillWidth: true
                placeholderText: qsTr("XKB key, e.g. a, Return, F5 or XF86AudioMute")
                onTextEdited: recorder.conflict = ""
            }
            HnLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                rawText: recorder.conflict ? qsTr("Replace %1 for this combination across all managed sessions?").arg(recorder.conflict) : recorder.error
                visible: rawText.length > 0
            }
            RowLayout {
                Controls.Button {
                    text: recorder.conflict ? qsTr("Replace across sessions") : qsTr("Assign")
                    enabled: manual.checked ? !!key.text : !!recorder.candidate
                    onClicked: {
                        root.editor.stop();
                        if (manual.checked)
                            recorder.candidate = recorder.manualCombination();
                        recorder.assign(!!recorder.conflict);
                    }
                }
                Controls.Button {
                    visible: !manual.checked
                    text: qsTr("Record again")
                    onClicked: {
                        recorder.conflict = recorder.error = recorder.candidate = "";
                        root.editor.record();
                    }
                }
            }
        }
    }

    Sheet {
        id: command
        property string action
        title: qsTr("Custom command")
        function openFor(id: string, label: string, line: string): void {
            action = id;
            name.text = label;
            program.text = line;
            problem.rawText = "";
            open();
        }
        contentItem: ColumnLayout {
            Controls.TextField {
                id: name
                Layout.fillWidth: true
                placeholderText: qsTr("Name")
            }
            Controls.TextField {
                id: program
                Layout.fillWidth: true
                placeholderText: qsTr("Program and quoted arguments")
            }
            HnLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                rawText: qsTr("Use sh -c 'command1 | command2' for shell expressions.")
            }
            HnLabel {
                id: problem
                visible: rawText.length > 0
            }
            Controls.Button {
                text: qsTr("Done")
                onClicked: {
                    problem.rawText = root.editor.command(command.action, name.text, program.text);
                    if (!problem.rawText)
                        command.close();
                }
            }
        }
    }

    Sheet {
        id: apps
        title: qsTr("Add application")
        height: Math.min(520, root.height)
        contentItem: ColumnLayout {
            Controls.TextField {
                id: filter
                Layout.fillWidth: true
                placeholderText: qsTr("Search installed applications")
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.editor.applications.filter(app => app.name.toLowerCase().includes(filter.text.toLowerCase()))
                delegate: HnListDelegate {
                    id: appRow
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.name
                    onClicked: {
                        root.editor.addApplication(appRow.modelData.id);
                        apps.close();
                    }
                }
                HnLabel {
                    visible: !root.editor.applications.length
                    rawText: qsTr("No applications found")
                }
            }
        }
    }
    Sheet {
        id: reset
        title: qsTr("Restore all shortcut defaults?")
        standardButtons: Controls.Dialog.Reset | Controls.Dialog.Cancel
        onReset: { root.editor.reset(""); close(); }
        contentItem: HnLabel {
            wrapMode: Text.WordWrap
            rawText: qsTr("This also removes custom commands, added applications and replacement approvals from the profile.")
        }
    }
}
