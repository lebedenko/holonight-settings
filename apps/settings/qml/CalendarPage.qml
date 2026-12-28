pragma ComponentBehavior: Bound
import HolonightSettings
import Holonight.Core
import Holonight.Controls
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls

Controls.ScrollView {
    id: root
    required property ShellSettingsEditModel editModel
    required property CalendarEditModel calendar
    property string expanded: ""
    padding: 24
    contentWidth: availableWidth

    component Heading: HnSectionHeader {
        sizeRole: HnControlSize.Compact
        isCategoryMode: true
        showPrefix: true
        dividerVisible: false
        Layout.fillWidth: true
    }

    component Card: HnSurfaceFrame {
        default property alias contents: body.data
        surfaceRole: HnSurfaceRole.Card
        Layout.fillWidth: true
        implicitHeight: body.implicitHeight + 28
        ColumnLayout {
            id: body
            anchors.fill: parent
            anchors.margins: 14
            spacing: 8
        }
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: 12
        Heading { titleText: qsTr("General") }
        Card {
            RowLayout {
                Layout.fillWidth: true
                HnLabel { rawText: qsTr("First day of week"); Layout.fillWidth: true }
                Controls.ComboBox {
                    objectName: "calendarWeekStart"
                    Accessible.name: qsTr("First day of week")
                    model: [qsTr("Monday"), qsTr("Sunday")]
                    currentIndex: root.editModel.calendarWeekStart === "Sun" ? 1 : 0
                    onActivated: index => root.editModel.calendarWeekStart = index ? "Sun" : "Mon"
                }
            }
        }
        RowLayout {
            Layout.topMargin: 8
            Heading { titleText: qsTr("Calendars") }
            Controls.Button {
                id: add
                objectName: "addCalendar"
                text: qsTr("+ Add calendar")
                highlighted: true
                onClicked: choices.popup()
                Controls.Menu {
                    id: choices
                    Controls.MenuItem { text: qsTr("ICS subscription"); onTriggered: editor.begin("", false) }
                    Controls.MenuItem { text: qsTr("CalDAV account"); onTriggered: editor.begin("", true) }
                }
            }
        }
        Card {
            objectName: "noCalendars"
            visible: root.calendar.accounts.length === 0
            HnLabel { rawText: qsTr("No calendars added"); role: HnTypographyRole.Subheading }
            HnLabel {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: HoloniightPalette.textSecondary
                rawText: qsTr("Subscribe to an ICS calendar or connect a CalDAV account to see events in the sidebar.")
            }
        }
        Repeater {
            model: root.calendar.accounts
            delegate: Card {
                id: card
                objectName: "calendarCard-" + key
                required property var modelData
                readonly property string key: modelData.key
                readonly property var status: root.calendar.statuses[key]
                readonly property bool canSync: modelData.saved && !!status && !status.busy
                readonly property bool open: root.expanded === key
                RowLayout {
                    Layout.fillWidth: true
                    Controls.ToolButton {
                        visible: card.modelData.dav
                        text: card.open ? "▾" : "▸"
                        Accessible.name: qsTr("Show calendars for %1").arg(card.modelData.label)
                        onClicked: root.expanded = card.open ? "" : card.key
                    }
                    ColorButton {
                        visible: !card.modelData.dav
                        account: card.key
                        info: card.modelData.collections[0]
                        label: card.modelData.label
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        HnLabel {
                            Layout.fillWidth: true
                            rawText: card.modelData.label
                            elide: Text.ElideRight
                            role: HnTypographyRole.Subheading
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            rawText: (card.modelData.dav ? qsTr("CalDAV") : qsTr("ICS subscription")) + " · " + card.modelData.host
                            color: HoloniightPalette.textSecondary
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            rawText: !card.modelData.saved ? qsTr("Unsaved changes")
                                : !card.status ? qsTr("Sync status unavailable")
                                : card.status.busy ? qsTr("Synchronizing…")
                                : card.status.last ? qsTr("Synced %1").arg(Qt.formatDateTime(new Date(card.status.last), Locale.ShortFormat))
                                : qsTr("Not yet synced")
                            color: HoloniightPalette.textSecondary
                        }
                        HnLabel {
                            Layout.fillWidth: true
                            visible: card.modelData.saved && rawText.length > 0
                            rawText: card.status?.error ?? ""
                            wrapMode: Text.Wrap
                            color: HoloniightPalette.warning
                        }
                    }
                    Controls.Button {
                        text: qsTr("Retry")
                        visible: card.canSync && !!card.status?.error
                        onClicked: root.calendar.sync(card.key)
                    }
                    Controls.ToolButton {
                        text: "⋯"
                        Accessible.name: qsTr("Actions for %1").arg(card.modelData.label)
                        onClicked: actions.popup()
                        Controls.Menu {
                            id: actions
                            Controls.MenuItem { text: qsTr("Edit"); onTriggered: editor.begin(card.key, card.modelData.dav) }
                            Controls.MenuItem { text: qsTr("Sync now"); enabled: card.canSync; onTriggered: root.calendar.sync(card.key) }
                            Controls.MenuItem {
                                text: qsTr("Remove")
                                onTriggered: {
                                    confirm.key = card.key
                                    confirm.open()
                                }
                            }
                        }
                    }
                }
                Repeater {
                    model: card.open ? card.modelData.collections : []
                    delegate: RowLayout {
                        id: collection
                        required property var modelData
                        Layout.fillWidth: true
                        Controls.CheckBox {
                            id: selectedBox
                            Accessible.name: collection.modelData.name
                            checked: (!card.modelData.include.length || card.modelData.include.includes(collection.modelData.name))
                                     && !card.modelData.exclude.includes(collection.modelData.name)
                            onToggled: {
                                const fields = root.calendar.editor(card.key)
                                const name = collection.modelData.name
                                const current = fields.names.filter(n => (!fields.include.length || fields.include.includes(n))
                                                                     && !fields.exclude.includes(n))
                                fields.include = checked ? current.concat([name]) : current.filter(n => n !== name)
                                if (checked)
                                    fields.exclude = fields.exclude.filter(n => n !== name)
                                if (!fields.include.length) {
                                    checked = true
                                    editor.begin(card.key, true)
                                } else {
                                    root.calendar.apply(card.key, fields)
                                }
                            }
                        }
                        ColorButton {
                            account: card.key
                            info: collection.modelData
                            label: collection.modelData.name
                        }
                        HnLabel {
                            rawText: collection.modelData.name
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }
                Controls.Button {
                    visible: card.open && card.modelData.collections.length === 0
                    text: qsTr("Discover calendars")
                    onClicked: {
                        editor.begin(card.key, true)
                        editor.test()
                    }
                }
            }
        }
    }

    component ColorButton: Controls.ToolButton {
        id: swatch
        required property string account
        required property var info
        required property string label
        objectName: "calendarColor-" + account + "-" + (info?.id ?? "")
        Accessible.name: qsTr("Calendar color for %1").arg(label)
        onClicked: {
            chooser.account = account
            chooser.info = info
            custom.text = info.custom ? info.color : ""
            chooser.open()
            picker.forceActiveFocus()
        }
        Rectangle {
            anchors.centerIn: parent
            width: 16
            height: width
            radius: width / 2
            color: swatch.info ? root.calendar.indicatorColor(swatch.info.color, HoloniightPalette.surfaceElevated.toString()) : "transparent"
        }
    }

    Controls.Dialog {
        id: chooser
        objectName: "calendarColorDialog"
        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        palette: root.palette
        modal: true
        title: qsTr("Calendar color")
        property string account
        property var info
        width: Math.min(440, parent.width - 40)
        contentItem: ColumnLayout {
            spacing: 12
            HnColorPicker {
                id: picker
                objectName: "calendarPresets"
                Layout.fillWidth: true
                autoUpdateSelectedColor: false
                selectedColor: custom.acceptableInput ? custom.text : "transparent"
                onColorSelected: color => custom.text = color.toString()
            }
            RowLayout {
                Controls.TextField {
                    id: custom
                    objectName: "calendarHexColor"
                    Layout.fillWidth: true
                    placeholderText: qsTr("Automatic")
                    Accessible.name: qsTr("Custom color in #RRGGBB format")
                    validator: RegularExpressionValidator { regularExpression: /#[0-9a-fA-F]{6}/ }
                }
                Rectangle {
                    implicitWidth: 24
                    implicitHeight: 24
                    radius: width / 2
                    border.color: HoloniightPalette.borderPassive
                    color: custom.acceptableInput ? custom.text : (chooser.info?.automatic ?? "transparent")
                }
            }
            Controls.Button {
                text: qsTr("Reset to automatic")
                onClicked: custom.clear()
            }
        }
        footer: Controls.DialogButtonBox {
            Controls.Button { text: qsTr("Cancel"); onClicked: chooser.close() }
            Controls.Button {
                text: qsTr("Done")
                highlighted: true
                objectName: "applyCalendarColor"
                enabled: !custom.text.length || custom.acceptableInput
                onClicked: {
                    root.calendar.setColor(chooser.account, chooser.info.id, custom.text)
                    chooser.close()
                }
            }
        }
    }

    Controls.Dialog {
        id: confirm
        property string key
        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        palette: root.palette
        modal: true
        title: qsTr("Remove calendar?")
        footer: Controls.DialogButtonBox {
            Controls.Button { text: qsTr("Cancel"); onClicked: confirm.close() }
            Controls.Button {
                text: qsTr("Remove")
                onClicked: {
                    root.calendar.remove(confirm.key)
                    confirm.close()
                }
            }
        }
        HnLabel { rawText: qsTr("Events on the remote server will remain unchanged.") }
    }

    Controls.Dialog {
        id: editor
        objectName: "calendarEditor"
        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        palette: root.palette
        modal: true
        width: Math.min(500, parent.width - 40)
        height: Math.min(implicitHeight, parent.height - 40)
        title: dav ? qsTr("CalDAV account") : qsTr("ICS subscription")
        property string key
        property bool dav
        property var names: []
        property var selected: []
        property string message
        property bool verified
        function begin(account: string, isDav: bool) {
            const data = root.calendar.editor(account)
            key = account
            dav = isDav
            nameField.text = data.label || ""
            urlField.text = data.url || ""
            username.text = data.username || ""
            password.clear()
            includes.text = (data.include || []).join("\n")
            excludes.text = (data.exclude || []).join("\n")
            names = data.names || []
            selected = names.filter(n => (!data.include.length || data.include.includes(n)) && !data.exclude.includes(n))
            advanced.checked = false
            verified = account !== ""
            message = ""
            open()
            nameField.forceActiveFocus()
        }
        function invalidate() {
            root.calendar.cancelProbe()
            names = []
            verified = false
            message = ""
        }
        function lines(text: string): list<string> {
            return text.split("\n").filter(line => line.length > 0)
        }
        function fields(): var {
            const include = lines(includes.text)
            const exclude = lines(excludes.text)
            const selectionChanged = (!key && names.length > 0) || names.some(n => selected.includes(n) !==
                ((!include.length || include.includes(n)) && !exclude.includes(n)))
            return {dav, label: nameField.text, url: urlField.text, username: username.text, password: password.text,
                    names, include: selectionChanged ? selected : include,
                    exclude: selectionChanged ? exclude.filter(n => !selected.includes(n)) : exclude}
        }
        function test() {
            message = ""
            root.calendar.probe(key, fields())
        }
        onClosed: {
            root.calendar.cancelProbe()
            password.clear()
            urlField.clear()
        }
        Connections {
            target: root.calendar
            function onTested(error: string, calendars: list<string>) {
                editor.verified = !error
                editor.message = error || (editor.dav ? qsTr("Connected") : qsTr("Valid calendar subscription"))
                if (!error && editor.dav) {
                    const include = editor.lines(includes.text)
                    const exclude = editor.lines(excludes.text)
                    editor.names = calendars
                    editor.selected = calendars.filter(n => (!include.length || include.includes(n)) && !exclude.includes(n))
                }
            }
        }
        contentItem: Controls.ScrollView {
            id: form
            contentWidth: availableWidth
            implicitHeight: inputs.implicitHeight + 16
            clip: true
            ColumnLayout {
                id: inputs
                width: form.availableWidth
                spacing: 8
                component Field: Controls.TextField {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                    Accessible.name: placeholderText
                }
                Field { id: nameField; objectName: "calendarName"; Layout.topMargin: 4; placeholderText: qsTr("Display name") }
                Field {
                    id: urlField
                    objectName: "calendarAddress"
                    placeholderText: editor.dav ? qsTr("Server URL") : editor.key ? qsTr("Leave blank to keep current URL") : qsTr("Subscription URL")
                    onTextEdited: editor.invalidate()
                }
                Field { id: username; visible: editor.dav; placeholderText: qsTr("Username"); onTextEdited: editor.invalidate() }
                Field {
                    id: password
                    visible: editor.dav
                    echoMode: TextInput.Password
                    placeholderText: editor.key ? qsTr("Password (leave blank to keep)") : qsTr("Password")
                    onTextEdited: editor.invalidate()
                }
                Controls.Button {
                    text: root.calendar.testing ? qsTr("Checking…") : editor.dav ? qsTr("Connect") : qsTr("Test subscription")
                    enabled: !root.calendar.testing
                    onClicked: editor.test()
                }
                HnLabel { rawText: editor.message; visible: !!rawText; wrapMode: Text.Wrap; Layout.fillWidth: true }
                RowLayout {
                    visible: editor.names.length > 0
                    Controls.Button { text: qsTr("Select all"); onClicked: editor.selected = editor.names }
                    Controls.Button { text: qsTr("Clear selection"); onClicked: editor.selected = [] }
                }
                Repeater {
                    model: editor.names
                    delegate: Controls.CheckBox {
                        required property string modelData
                        text: modelData
                        checked: editor.selected.includes(modelData)
                        onToggled: editor.selected = checked ? editor.selected.concat([modelData]) : editor.selected.filter(n => n !== modelData)
                    }
                }
                Controls.CheckBox {
                    id: advanced
                    visible: editor.dav && !editor.names.length
                    text: qsTr("Advanced")
                }
                HnLabel {
                    visible: advanced.visible && advanced.checked
                    rawText: qsTr("One calendar name per line. Leave Include empty for all calendars.")
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Controls.TextArea {
                    id: includes
                    visible: advanced.visible && advanced.checked
                    Layout.fillWidth: true
                    placeholderText: qsTr("Include")
                    Accessible.name: placeholderText
                }
                Controls.TextArea {
                    id: excludes
                    visible: advanced.visible && advanced.checked
                    Layout.fillWidth: true
                    placeholderText: qsTr("Exclude")
                    Accessible.name: placeholderText
                }
            }
        }
        footer: Controls.DialogButtonBox {
            Controls.Button {
                text: qsTr("Cancel")
                onClicked: editor.close()
            }
            Controls.Button {
                objectName: "applyCalendar"
                text: qsTr("Done")
                highlighted: true
                enabled: !root.calendar.testing && (editor.verified || (advanced.visible && advanced.checked))
                         && (!editor.names.length || editor.selected.length > 0)
                onClicked: {
                    const error = root.calendar.apply(editor.key, editor.fields())
                    if (error)
                        editor.message = error
                    else
                        editor.close()
                }
            }
        }
    }
}
