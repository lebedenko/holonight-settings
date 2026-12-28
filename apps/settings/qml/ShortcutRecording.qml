// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import "ShortcutFormat.js" as ShortcutFormat
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings

ShortcutSheet {
    id: recorder
    required property ShortcutEditModel editor
    required property var action
    property bool captured: false
    readonly property string combination: manual.checked ? manualCombination() : candidate
    followEnd: !!conflict || !!error
    onCombinationChanged: conflict = error = ""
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
        captured = false;
        previous = oldKey;
        candidate = conflict = error = "";
        manual.checked = false;
        key.clear();
        for (let i = 0; i < modifiers.count; ++i)
            (modifiers.itemAt(i) as Controls.CheckBox).checked = false;
        open();
    }
    function assign(approve: bool): void {
        const result = recorder.editor.assign(recorder.action.action, previous, candidate, approve);
        if (!result)
            close();
        else if (result.startsWith("replace:"))
            conflict = result.slice(8);
        else
            error = result;
    }
    onOpened: recorder.editor.record()
    onClosed: recorder.editor.stop()
    Connections {
        target: recorder.editor
        function onPreview(text: string): void { recorder.candidate = text; }
        function onCaptured(text: string): void { recorder.candidate = text; recorder.captured = true; }
        function onCancelled(): void { recorder.close(); }
    }
    HnLabel {
        Layout.fillWidth: true
        font.bold: true
        wrapMode: Text.Wrap
        rawText: recorder.action.name ?? ""
    }
    HnSurfaceFrame {
        Layout.fillWidth: true
        implicitHeight: (Window.window?.height ?? 800) <= 520 ? preview.implicitHeight + 16 : Math.max(92, preview.implicitHeight + 32)
        surfaceRole: HnSurfaceRole.Control
        borderColor: HoloniightPalette.borderFocus
        ShortcutKeys {
            id: preview
            objectName: "shortcutPreview"
            anchors.centerIn: parent
            width: Math.min(preferredWidth, parent.width - 24)
            prominent: true
            combinations: recorder.combination ? [recorder.combination] : []
            fallback: qsTr("Waiting for keys…")
        }
    }
    HnLabel {
        Layout.alignment: Qt.AlignHCenter
        visible: !manual.checked && !recorder.captured
        rawText: qsTr("Press a combination, or Escape to cancel.")
    }
    Controls.CheckBox {
        id: manual
        objectName: "manualShortcut"
        text: qsTr("Choose keys manually")
        onClicked: {
            recorder.captured = false;
            recorder.conflict = recorder.error = recorder.candidate = "";
            if (checked) {
                recorder.editor.stop();
                key.forceActiveFocus();
            } else {
                recorder.editor.record();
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
        wrapMode: Text.Wrap
        color: HoloniightPalette.warning
        rawText: recorder.conflict
            ? qsTr("%1 is assigned to %2. Reassigning it to %3 removes it from %2 across managed sessions.")
                .arg(ShortcutFormat.format([recorder.candidate], false)).arg(recorder.conflict).arg(recorder.action.name)
            : recorder.error
        visible: !!rawText
    }
    footerActions: [
        Controls.Button {
            visible: !manual.checked
            text: qsTr("Record again")
            onClicked: {
                recorder.captured = false;
                recorder.conflict = recorder.error = recorder.candidate = "";
                recorder.editor.record();
            }
        },
        Controls.Button {
            objectName: "applyShortcut"
            text: recorder.conflict ? qsTr("Reassign") : qsTr("Apply")
            highlighted: true
            enabled: manual.checked ? !!key.text : recorder.captured
            onClicked: {
                recorder.editor.stop();
                recorder.candidate = recorder.combination;
                recorder.assign(!!recorder.conflict);
            }
        }
    ]
}
