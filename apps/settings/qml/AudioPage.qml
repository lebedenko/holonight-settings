pragma ComponentBehavior: Bound

import Holonight.Core
import Holonight.Controls
import HolonightSettings
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts

Item {
    id: root
    required property AudioController audioController
    property int initialTab: 0
    property double cardId: -1
    readonly property var devices: audioController.devices
    readonly property var routes: audioController.routes
    readonly property var applications: groups()
    readonly property var cards: audioController.cards
    readonly property var card: cards.find(c => c.id === cardId) ?? cards[0] ?? ({})
    readonly property var endpoints: devices.filter(d => d.cardId === card.id)
    readonly property bool active: visible && Window.window?.visibility !== Window.Minimized
                                   && audioController.available && Controls.StackView.status !== Controls.StackView.Deactivating
    readonly property bool narrow: body.width < 660
    property var testDevice: ({})
    property var bulk: []
    property string report: ""
    property var repairCard: ({})
    property var repairEndpoint: ({})
    property string repairProfile: ""
    function requestRecovery(endpoint, profile) {
        repairCard = card
        repairEndpoint = endpoint
        repairProfile = profile
        recoveryDialog.open()
    }
    property string saveStatus: ""

    function selectTab(tab) {
        tabs.currentIndex = tab
    }

    function inspect(id) {
        cardId = id
        selectTab(2)
    }

    function test(device, side) {
        testDevice = device
        session.start(device, side)
    }

    function moveAll(streams) {
        if (streams.some(r => r.recording)) {
            bulk = streams
            confirmation.open()
        } else {
            audioController.useDefaults(streams)
        }
    }

    function groups() {
        const result = []
        for (const route of routes) {
            let group = result.find(g => g.key === route.applicationKey)
            if (!group) {
                group = {key: route.applicationKey, name: route.applicationName || qsTr("Unknown application"), streams: []}
                result.push(group)
            }
            group.streams.push(route)
        }
        return result
    }

    function issue(c) {
        const activeProfile = c.profiles?.find(p => p.name === c.active)
        if (activeProfile?.outputs && !activeProfile.inputs)
            return qsTr("Playback-only profile")
        if (activeProfile?.inputs && !devices.some(d => d.input && d.cardId === c.id))
            return qsTr("Capture endpoint missing from active profile")
        if (devices.some(d => d.cardId === c.id && !d.selectable))
            return qsTr("Jack unavailable")
        return ""
    }

    onActiveChanged: {
        if (!active) session.cancel()
        session.inspect(active && tabs.currentIndex === 2 ? card : {})
    }
    onCardChanged: session.inspect(active && tabs.currentIndex === 2 ? card : {})
    onDevicesChanged: {
        if (session.running && !devices.some(d => !!d.input === !!testDevice.input && d.name === testDevice.name
                && d.deviceId === testDevice.deviceId && d.cardId === testDevice.cardId
                && d.portName === testDevice.portName && d.selectable && !d.muted && d.isDefault))
            session.cancel()
    }
    Controls.StackView.onDeactivating: session.cancel()
    AudioSession { id: session; objectName: "audioSession" }

    component Caption: HnLabel {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        role: HnTypographyRole.Body
        wrapMode: Text.Wrap
        color: HoloniightPalette.textSecondary
    }
    component Heading: HnLabel {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        role: HnTypographyRole.Subheading
        wrapMode: Text.Wrap
    }
    component Card: HnSurfaceFrame {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        fillColor: HoloniightPalette.surfaceElevated
        borderColor: HoloniightPalette.borderPassive
        implicitHeight: contents.implicitHeight + 32
        default property alias items: contents.data
        ColumnLayout {
            id: contents
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10
        }
    }
    component Volume: RowLayout {
        id: volumeRow
        required property var item
        required property bool isStream
        readonly property bool input: !!(isStream ? item.recording : item.input)
        readonly property string title: (isStream ? item.applicationName : item.displayName) ?? ""
        function update(value, mute) {
            if (isStream)
                root.audioController.changeStream(input, item.streamId, value, mute)
            else
                root.audioController.changeDevice(input, item.deviceId, value, mute)
        }
        Layout.fillWidth: true
        Controls.Button {
            readonly property string muteAction: volumeRow.item.muted ? qsTr("Unmute") : qsTr("Mute")
            icon.name: volumeRow.input
                    ? (volumeRow.item.muted ? "microphone-sensitivity-muted" : "audio-input-microphone")
                    : (volumeRow.item.muted ? "audio-volume-muted" : "audio-volume-high")
            text: muteAction
            display: Controls.AbstractButton.IconOnly
            Accessible.name: muteAction + " " + volumeRow.title
            Controls.ToolTip.visible: hovered || activeFocus
            Controls.ToolTip.text: Accessible.name
            onClicked: volumeRow.update(-1, !volumeRow.item.muted)
        }
        Controls.Slider {
            Layout.fillWidth: true
            Layout.minimumWidth: 40
            from: 0
            to: 100
            stepSize: 1
            enabled: !volumeRow.isStream || (volumeRow.item.hasVolume && volumeRow.item.volumeWritable)
            value: volumeRow.item.volume ?? 0
            Accessible.name: qsTr("%1 volume").arg(volumeRow.title)
            onMoved: volumeRow.update(Math.round(value), false)
        }
        HnLabel {
            rawText: volumeRow.isStream && !volumeRow.item.hasVolume ? qsTr("Unknown") : (volumeRow.item.volume ?? 0) + "%"
        }
    }
    component DevicePanel: Card {
        id: panel
        required property bool input
        readonly property var options: root.devices.filter(d => !!d.input === panel.input)
        readonly property var selected: options.find(d => d.isDefault) ?? ({})
        Layout.alignment: Qt.AlignTop
        RowLayout {
            Layout.fillWidth: true
            Heading { rawText: panel.input ? qsTr("Input") : qsTr("Output") }
            Controls.Button {
                objectName: panel.input ? "testMic" : "testSound"
                text: panel.input ? qsTr("Test mic") : qsTr("Test sound")
                enabled: !!panel.selected.selectable && !session.running
                onClicked: root.test(panel.selected, 0)
            }
        }
        Volume {
            objectName: panel.input ? "audioInputVolume" : "audioMasterVolume"
            item: panel.selected
            isStream: false
            visible: panel.selected.isDefault ?? false
            enabled: !!panel.selected.selectable
        }
        RowLayout {
            visible: !panel.input && !!panel.selected.stereoTest
            Layout.fillWidth: true
            Controls.Button {
                Layout.fillWidth: true
                text: qsTr("Left")
                enabled: !session.running && !!panel.selected.selectable
                onClicked: root.test(panel.selected, 1)
            }
            Controls.Button {
                Layout.fillWidth: true
                text: qsTr("Right")
                enabled: !session.running && !!panel.selected.selectable
                onClicked: root.test(panel.selected, 2)
            }
        }
        Caption { visible: !panel.options.length; rawText: qsTr("No devices") }
        Repeater {
            model: panel.input ? root.audioController.inputs : root.audioController.outputs
            delegate: Controls.ItemDelegate {
                id: choice
                required property string displayName
                required property string details
                required property bool isDefault
                required property bool selectable
                required property int deviceId
                required property string iconName
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                objectName: "audioDevice-" + deviceId
                highlighted: isDefault
                enabled: selectable
                text: displayName + (isDefault ? qsTr(" · Default") : "") + "\n" + details
                icon.name: iconName
                Accessible.name: text
                Controls.ToolTip.visible: hovered || activeFocus
                Controls.ToolTip.text: text
                onClicked: {
                    if (panel.input) root.audioController.setDefaultInput(deviceId)
                    else root.audioController.setDefaultOutput(deviceId)
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12
        Caption {
            objectName: "audioServiceStatus"
            rawText: root.audioController.available ? qsTr("Audio service connected") : qsTr("Audio service unavailable")
        }
        Controls.TabBar {
            id: tabs
            objectName: "audioTabs"
            Layout.fillWidth: true
            currentIndex: root.initialTab
            onCurrentIndexChanged: {
                session.cancel()
                session.inspect(currentIndex === 2 && root.active ? root.card : {})
                scroll.contentY = 0
            }
            Controls.TabButton { text: qsTr("Devices") }
            Controls.TabButton { text: qsTr("Applications") }
            Controls.TabButton { text: qsTr("Diagnostics") }
        }
        Flickable {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: body.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            function reveal(item) {
                let ancestor = item
                while (ancestor && ancestor !== body) ancestor = ancestor.parent
                if (!ancestor) return
                const y = item.mapToItem(body,0,0).y
                contentY = Math.max(0, Math.min(y, Math.max(contentY, y + item.height - height)))
            }
            Connections {
                target: root.Window.window
                function onActiveFocusItemChanged() { scroll.reveal(root.Window.window.activeFocusItem) }
            }
            ColumnLayout {
                id: body
                width: scroll.width - 12
                spacing: 14
                enabled: root.audioController.available
                GridLayout {
                    objectName: "audioDeviceGrid"
                    Layout.fillWidth: true
                    columns: root.narrow ? 1 : 2
                    visible: tabs.currentIndex === 0
                    columnSpacing: 16
                    rowSpacing: 16
                    DevicePanel { input: false; objectName: "audioOutputDevices" }
                    DevicePanel { input: true; objectName: "audioInputDevices" }
                }
                Card {
                    visible: tabs.currentIndex === 0 && (session.running || !!session.result.status)
                    Heading { rawText: root.testDevice.displayName ?? "" }
                    Controls.ProgressBar {
                        Layout.fillWidth: true
                        visible: !!root.testDevice.input
                        value: session.result.level ?? 0
                    }
                    Caption {
                        rawText: {
                            const r = session.result
                            if (session.running) return root.testDevice.input ? qsTr("Speak for three seconds") : qsTr("Playing test tone")
                            switch (r.status) {
                            case "muted": return qsTr("Device muted")
                            case "failed": return qsTr("Could not connect to this device")
                            case "missing": return qsTr("Incomplete microphone sample")
                            case "silence": return qsTr("Digital silence · Peak −∞ dBFS · RMS −∞ dBFS")
                            case "measured": return qsTr("Peak %1 dBFS · RMS %2 dBFS").arg(r.peak).arg(r.rms)
                                + (r.clipping ? qsTr(" · Possible clipping") : "")
                            case "played": return qsTr("Did you hear the tone?")
                            case "heard": return qsTr("Tone heard")
                            case "inaudible": return qsTr("Tone inaudible")
                            default: return ""
                            }
                        }
                    }
                    Controls.Button { visible: session.running; text: qsTr("Cancel"); onClicked: session.cancel() }
                    RowLayout {
                        visible: session.result.status === "played"
                        Controls.Button { text: qsTr("Yes"); onClicked: session.confirm(true) }
                        Controls.Button { text: qsTr("No"); onClicked: session.confirm(false) }
                    }
                    Controls.Button {
                        visible: ["inaudible","silence","failed"].includes(session.result.status)
                        text: qsTr("Diagnostics")
                        onClicked: root.inspect(root.testDevice.cardId)
                    }
                }
                Repeater {
                    model: tabs.currentIndex === 0 ? root.cards : []
                    delegate: Controls.Button {
                        required property var modelData
                        Layout.fillWidth: true
                        visible: root.issue(modelData) !== ""
                        text: (modelData.model || qsTr("Audio card")) + " · " + root.issue(modelData)
                        onClicked: root.inspect(modelData.id)
                    }
                }
                RowLayout {
                    visible: tabs.currentIndex !== 2
                    Layout.fillWidth: true
                    Heading { rawText: qsTr("Active streams") }
                    Controls.Button {
                        visible: tabs.currentIndex === 0
                        text: qsTr("Applications")
                        onClicked: root.selectTab(1)
                    }
                    Controls.Button {
                        visible: tabs.currentIndex === 1
                        text: qsTr("Use current defaults")
                        enabled: root.routes.length > 0 && Object.keys(root.audioController.pending).length === 0
                        onClicked: root.moveAll(root.routes)
                    }
                }
                Caption {
                    visible: tabs.currentIndex !== 2 && !root.routes.length
                    rawText: qsTr("No active streams")
                }
                Caption {
                    visible: tabs.currentIndex === 1 && root.audioController.failures > 0
                    rawText: qsTr("Could not confirm %1 moves").arg(root.audioController.failures)
                    color: HoloniightPalette.error
                }
                Repeater {
                    model: tabs.currentIndex === 2 ? 0 : root.applications.length
                    delegate: Card {
                        id: group
                        required property int index
                        readonly property var modelData: root.applications[index] ?? ({streams: [],name: ""})
                        RowLayout {
                            Layout.fillWidth: true
                            Heading { rawText: group.modelData.name }
                            Controls.Button {
                                visible: tabs.currentIndex === 1
                                text: qsTr("Use current defaults")
                                enabled: Object.keys(root.audioController.pending).length === 0
                                onClicked: root.moveAll(group.modelData.streams)
                            }
                        }
                        Repeater {
                            model: group.modelData.streams.length
                            delegate: ColumnLayout {
                                id: stream
                                required property int index
                                readonly property var modelData: group.modelData.streams[index] ?? ({})
                                readonly property var options: root.devices.filter(d => !!d.input === modelData.recording)
                                readonly property var target: root.audioController.pending[modelData.streamId + (modelData.recording ? "i" : "o")]
                                Layout.fillWidth: true
                                Caption {
                                    objectName: "audioRoute-" + stream.modelData.streamId
                                    rawText: (stream.modelData.recording ? qsTr("Recording") : qsTr("Playback")) + " · "
                                          + (stream.modelData.endpoint?.displayName || qsTr("Unknown endpoint"))
                                          + (stream.modelData.different ? qsTr(" · Different from default") : "")
                                          + (stream.modelData.endpoint?.selectable === false ? qsTr(" · Jack unavailable") : "")
                                }
                                Caption {
                                    visible: tabs.currentIndex === 1 && !!stream.modelData.name
                                    rawText: stream.modelData.name
                                }
                                Controls.ComboBox {
                                    id: chooser
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    visible: tabs.currentIndex === 1
                                    Controls.ToolTip.visible: hovered || activeFocus
                                    Controls.ToolTip.text: (stream.modelData.endpoint?.displayName ?? "") + "\n"
                                          + (stream.modelData.endpoint?.details ?? "")
                                    enabled: stream.modelData.movable && stream.target === undefined
                                    model: stream.options
                                    textRole: "displayName"
                                    currentIndex: stream.options.findIndex(d => d.deviceId === stream.modelData.currentDevice)
                                    delegate: Controls.ItemDelegate {
                                        required property var modelData
                                        required property int index
                                        width: chooser.width
                                        enabled: modelData.selectable
                                        text: modelData.displayName + "\n" + modelData.details
                                        highlighted: chooser.highlightedIndex === index
                                        Controls.ToolTip.visible: hovered || activeFocus
                                        Controls.ToolTip.text: text
                                    }
                                    onActivated: index => {
                                        const destination = stream.options[index]
                                        currentIndex = stream.options.findIndex(d => d.deviceId === stream.modelData.currentDevice)
                                        if (destination.selectable)
                                            root.audioController.move(stream.modelData.recording, stream.modelData.streamId, destination.deviceId)
                                    }
                                }
                                Caption {
                                    visible: stream.target !== undefined
                                    rawText: qsTr("Waiting for %1").arg(stream.options.find(d => d.deviceId === stream.target)?.displayName ?? "")
                                }
                                Volume { visible: tabs.currentIndex === 1; item: stream.modelData; isStream: true }
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: tabs.currentIndex === 2
                    Layout.fillWidth: true
                    spacing: 12
                    Controls.ComboBox {
                        Layout.fillWidth: true
                        model: root.cards
                        textRole: "model"
                        currentIndex: root.cards.findIndex(c => c.id === root.card.id)
                        onActivated: index => root.cardId = root.cards[index].id
                    }
                    Caption { visible: !root.cards.length; rawText: qsTr("No audio cards") }
                    Card {
                        visible: !!root.cards.length
                        Heading { rawText: root.card.model ?? "" }
                        Caption { rawText: [root.card.vendor,root.card.bus,root.card.vendorId,root.card.productId].filter(Boolean).join(" · ") }
                        Caption { rawText: root.card.name ?? "" }
                        Caption { rawText: root.issue(root.card); visible: rawText.length > 0; color: HoloniightPalette.warning }
                        Heading { rawText: qsTr("Profiles") }
                        Repeater {
                            model: root.card.profiles ?? []
                            delegate: RowLayout {
                                id: profileRow
                                required property var modelData
                                Layout.fillWidth: true
                                Caption {
                                    rawText: profileRow.modelData.description
                                           + (root.card.active === profileRow.modelData.name ? qsTr(" · Active") : "")
                                           + (profileRow.modelData.available ? "" : qsTr(" · Unavailable"))
                                }
                                Controls.Button {
                                    visible: profileRow.modelData.available && root.card.active !== profileRow.modelData.name
                                    enabled: session.recovery !== "pending"
                                    text: qsTr("Use profile")
                                    onClicked: root.requestRecovery({},profileRow.modelData.name)
                                }
                            }
                        }
                        Heading { rawText: qsTr("Ports") }
                        Repeater {
                            model: root.card.ports ?? []
                            delegate: Caption {
                                required property var modelData
                                rawText: modelData.description + " · " + (modelData.availability === 1 ? qsTr("Unavailable")
                                       : modelData.availability === 2 ? qsTr("Available") : qsTr("Unknown"))
                            }
                        }
                    }
                    Repeater {
                        model: root.endpoints
                        delegate: Card {
                            required property var modelData
                            id: endpoint
                        Heading { rawText: endpoint.modelData.displayName }
                            Caption { rawText: endpoint.modelData.details + " · " + endpoint.modelData.volume + "%"
                                + (endpoint.modelData.muted ? qsTr(" · Muted") : "") }
                            Caption { rawText: endpoint.modelData.name }
                            Caption {
                                rawText: endpoint.modelData.portDescription + " · " + endpoint.modelData.sampleRate + " Hz"
                            }
                            readonly property var conflict: session.conflict(root.card,modelData,session.evidence)
                            Caption {
                                visible: !!endpoint.conflict.name
                                color: HoloniightPalette.warning
                                rawText: qsTr("%1 is off on the active path while software mute is off.").arg(endpoint.conflict.name)
                            }
                            Controls.Button {
                                visible: !!endpoint.conflict.name
                                enabled: session.recovery !== "pending"
                                text: qsTr("Restore switch")
                                onClicked: root.requestRecovery(endpoint.modelData,"")
                            }
                        }
                    }
                    Card {
                        visible: !!root.cards.length
                        Heading { rawText: qsTr("Mixer") }
                        Caption { rawText: qsTr("Software mixer") + " · " + (session.evidence.softMixer || qsTr("Unknown")) }
                        Caption { visible: !session.evidence.controls?.length; rawText: qsTr("ALSA controls unavailable") }
                        Repeater {
                            model: session.evidence.controls ?? []
                            delegate: Caption {
                                required property var modelData
                                rawText: modelData.name + " · " + (modelData.channels.length
                                    ? modelData.channels.map(v => modelData.switch ? (v ? qsTr("On") : qsTr("Off")) : v).join(" / ")
                                    : qsTr("Inaccessible"))
                            }
                        }
                    }
                    Repeater {
                        model: root.routes.filter(r => r.endpoint?.cardId === root.card.id)
                        delegate: Caption {
                            required property var modelData
                            rawText: (modelData.applicationName || qsTr("Unknown application")) + " · " + modelData.endpoint.displayName
                        }
                    }
                    Caption {
                        visible: session.recovery !== ""
                        rawText: session.recovery === "pending" ? qsTr("Checking the device and applying the change…")
                            : session.recovery === "success" ? qsTr("Change verified") : qsTr("Could not verify the change. Check the current state.")
                    }
                    Controls.Button {
                        text: qsTr("Export report")
                        onClicked: {
                            root.report = session.preview(root.cards,root.devices,root.routes)
                            root.saveStatus = ""
                            preview.open()
                        }
                    }
                    Caption { visible: !!root.saveStatus; rawText: root.saveStatus }
                }
            }
        }
    }
    Controls.Dialog {
        id: recoveryDialog
        title: qsTr("Confirm audio change")
        modal: true
        anchors.centerIn: parent
        standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
        onAccepted: {
            if (root.active && root.repairCard.id === root.card.id && root.repairCard.serial === root.card.serial)
                session.recover(root.repairCard,root.repairEndpoint,root.repairProfile)
        }
        Caption {
            width: Math.min(380, root.width - 64)
            rawText: root.repairProfile
                ? qsTr("Switch to %1? Streams may move and applications may immediately receive microphone audio.").arg(root.repairProfile)
                : root.repairEndpoint.input
                    ? qsTr("Restore Mic Capture Switch? Applications may immediately receive microphone audio.")
                    : qsTr("Restore PCM Playback Switch? Playback volume will be reduced to at most 15% first.")
        }
    }
    Controls.Dialog {
        id: confirmation
        modal: true
        anchors.centerIn: parent
        title: qsTr("Move recording streams?")
        standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
        onAccepted: root.audioController.useDefaults(root.bulk)
        Caption { width: Math.min(360, root.width - 64); rawText: qsTr("Applications may immediately receive audio from the default microphone. Only current streams will move.") }
    }
    Controls.Dialog {
        id: preview
        title: qsTr("Report preview")
        anchors.centerIn: parent
        width: Math.min(root.width - 32, 680)
        height: root.height - 32
        modal: true
        standardButtons: Controls.Dialog.Save | Controls.Dialog.Cancel
        onAccepted: saveDialog.open()
        Controls.ScrollView {
            Controls.TextArea { readOnly: true; text: root.report; wrapMode: Text.Wrap }
        }
    }
    Dialogs.FileDialog {
        id: saveDialog
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("JSON files (*.json)")]
        onAccepted: root.saveStatus = session.save(selectedFile,root.report) ? qsTr("Report saved") : qsTr("Could not save report")
    }
}
