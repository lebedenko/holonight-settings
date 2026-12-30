pragma ComponentBehavior: Bound

import HolonightSettings
import Holonight.Core
import Holonight.Controls
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts

Item {
    id: root
    required property FileTypesModel editModel
    property string selected: ""
    readonly property var detail: {
        const rows = editModel.types;
        return selected && rows.some(row => row.name === selected) ? editModel.details(selected) : null;
    }
    readonly property var common: [
        "application/pdf", "text/plain", "text/html", "text/csv", "application/rtf",
        "application/vnd.oasis.opendocument.text", "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
        "application/vnd.oasis.opendocument.spreadsheet", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
        "application/vnd.openxmlformats-officedocument.presentationml.presentation",
        "image/jpeg", "image/png", "image/webp", "image/gif", "image/svg+xml",
        "audio/mpeg", "audio/flac", "audio/ogg", "video/mp4", "video/x-matroska", "video/webm",
        "application/zip", "application/x-7z-compressed", "application/x-tar", "application/gzip",
        "application/json", "application/xml", "text/markdown"
    ]
    readonly property var rows: {
        const query = search.text.trim().toLowerCase();
        const all = editModel.types;
        if (!query && scope.currentIndex === 0) {
            const byName = new Map(all.map(row => [row.name, row]));
            const frequent = common.map(name => byName.get(name)).filter(row => !!row);
            if (frequent.length)
                return frequent;
        }
        return all.filter(row => (scope.currentIndex !== 2 || row.custom)
            && [row.name, row.description, row.patterns, row.app].some(value => value.toLowerCase().includes(query)));
    }
    readonly property string chevron: "qrc:/HolonightSettings/settings-navigation/chevron.svg"
    Component.onCompleted: editModel.open()

    function showEditor(creating: bool): void {
        editor.creating = creating;
        mimeName.text = creating ? "" : selected;
        description.text = creating ? "" : detail.description;
        iconName.text = creating ? "" : detail.icon;
        patterns.text = creating ? "" : detail.patterns;
        editor.message = "";
        editor.open();
        (creating ? mimeName : description).forceActiveFocus();
    }

    function openType(name: string): void {
        selected = name;
        rules.checked = false;
        manage.checked = false;
        settings.open();
    }

    component Artwork: Item {
        id: artwork
        required property string iconName
        property bool application: false
        property color foreground: HoloniightPalette.textSecondary
        implicitWidth: 28
        implicitHeight: 28
        HnIcon {
            id: original
            anchors.centerIn: parent
            size: artwork.application ? 22 : 28
            rendering: HnIcon.Original
            readonly property string fallbackName: artwork.application ? "application-x-executable" : "text-x-generic"
            function resolveName(revision: int): string {
                const candidates = artwork.iconName ? [artwork.iconName, fallbackName] : [fallbackName]
                return HnIconProvider.resolve(candidates, size, Screen.devicePixelRatio)
            }
            name: resolveName(HnIconProvider.themeRevision)
        }
        HnIcon {
            anchors.centerIn: parent
            visible: !original.name || original.hasError
            size: 20
            normalColor: artwork.foreground
            source: "qrc:/HolonightSettings/settings-navigation/" + (artwork.application ? "launcher" : "integrations") + ".svg"
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            HnSearchField {
                id: search
                objectName: "fileTypeSearch"
                Layout.fillWidth: true
                placeholderText: root.width < 740 ? qsTr("Search") : qsTr("Search types or apps")
                Accessible.name: placeholderText
                KeyNavigation.down: list
                onAccepted: if (list.count) root.openType(root.rows[0].name)
                onTextEdited: if (scope.currentIndex === 0 && text.trim()) scope.currentIndex = 1
            }
            Controls.ComboBox {
                id: scope
                Accessible.name: qsTr("File type filter")
                model: [qsTr("Common"), qsTr("All types"), qsTr("My changes")]
                Layout.preferredWidth: root.width < 740 ? 140 : 158
                implicitContentWidthPolicy: Controls.ComboBox.WidestText
                onActivated: search.clear()
            }
            Controls.Button {
                text: qsTr("Test a file")
                onClicked: filePicker.open()
            }
            Controls.Button {
                text: qsTr("Add file type")
                onClicked: root.showEditor(true)
            }
        }
        HnLabel {
            visible: rawText.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            rawText: root.editModel.error
        }
        HnSurfaceFrame {
            Layout.fillWidth: true
            Layout.fillHeight: true
            surfaceRole: HnSurfaceRole.Card
            fillColor: HoloniightPalette.surfaceElevated
            borderColor: HoloniightPalette.borderPassive
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 16
                    Layout.preferredHeight: 40
                    spacing: 0
                    HnLabel {
                        Layout.preferredWidth: list.width * 0.56
                        role: HnTypographyRole.Caption
                        color: HoloniightPalette.textSecondary
                        rawText: qsTr("File type")
                    }
                    HnLabel {
                        role: HnTypographyRole.Caption
                        color: HoloniightPalette.textSecondary
                        rawText: qsTr("Default app")
                    }
                }
                HnSeparator { Layout.fillWidth: true }
                ListView {
                    id: list
                    objectName: "fileTypeList"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.rows
                    keyNavigationEnabled: true
                    activeFocusOnTab: true
                    Keys.onReturnPressed: if (currentItem) root.openType(root.rows[currentIndex].name)
                    Keys.onSpacePressed: if (currentItem) root.openType(root.rows[currentIndex].name)
                    Controls.ScrollBar.vertical: Controls.ScrollBar {}
                    delegate: HnListDelegate {
                        id: entry
                        required property var modelData
                        required property int index
                        width: list.width
                        height: Math.max(60, implicitHeight)
                        padding: 12
                        rightPadding: 18
                        topInset: 2
                        bottomInset: 2 + separator.height
                        currentItemSelects: false
                        focusPolicy: Qt.NoFocus
                        keyboardCursor: ListView.isCurrentItem && list.activeFocus
                        highlighted: settings.visible && root.selected === modelData.name
                        title: modelData.description || modelData.name
                        subtitle: modelData.patterns || (modelData.description ? modelData.name : "")
                        Accessible.description: subtitle + ", " + modelData.app
                        onClicked: {
                            list.currentIndex = index;
                            root.openType(modelData.name);
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            Artwork {
                                iconName: entry.modelData.icon
                                foreground: entry.secondaryForeground
                            }
                            ColumnLayout {
                                Layout.preferredWidth: list.width * 0.56 - 52
                                Layout.maximumWidth: Layout.preferredWidth
                                Layout.minimumWidth: 0
                                spacing: 3
                                HnLabel {
                                    Layout.fillWidth: true
                                    rawText: entry.title
                                    color: entry.contentForeground
                                    elide: Text.ElideRight
                                }
                                HnLabel {
                                    Layout.fillWidth: true
                                    role: HnTypographyRole.Caption
                                    color: entry.secondaryForeground
                                    rawText: entry.subtitle.replace(/\*\./g, ".").replace(/ /g, "   ")
                                    elide: Text.ElideRight
                                }
                            }
                            Artwork {
                                application: true
                                iconName: entry.modelData.appIcon
                                foreground: entry.secondaryForeground
                            }
                            HnLabel {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                rawText: entry.modelData.app
                                color: entry.contentForeground
                                elide: Text.ElideRight
                            }
                            HnIcon {
                                source: root.chevron
                                normalColor: entry.secondaryForeground
                                size: 16
                            }
                        }
                        HnSeparator {
                            id: separator
                            anchors.left: parent.left
                            anchors.leftMargin: 52
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                        }
                    }
                    HnLabel {
                        anchors.centerIn: parent
                        visible: list.count === 0
                        rawText: scope.currentIndex === 2 && !search.text ? qsTr("No custom file types or app choices")
                                                                         : qsTr("No matching file types")
                    }
                }
            }
        }
    }

    Dialogs.FileDialog {
        id: filePicker
        title: qsTr("Test a file")
        onAccepted: {
            testResult.rawText = root.editModel.preview(selectedFile);
            preview.open();
        }
    }
    SettingsDialog {
        id: preview
        title: qsTr("File test")
        dismissText: qsTr("Close")
        width: Math.min(480, root.width)
        HnLabel {
            id: testResult
            width: preview.availableWidth
            wrapMode: Text.Wrap
        }
    }

    SettingsDialog {
        id: settings
        objectName: "fileTypeSettings"
        title: root.detail?.description || root.selected
        dismissText: qsTr("Done")
        width: Math.min(560, root.width)
        height: Math.min(contents.implicitHeight + 164, root.height)
        onClosed: list.forceActiveFocus()
        onOpened: detailView.contentY = 0
        Controls.ScrollView {
            id: scroll
            anchors.fill: parent
            contentWidth: availableWidth
            clip: true
            Flickable {
                id: detailView
                contentWidth: width
                contentHeight: contents.implicitHeight
                ColumnLayout {
                    id: contents
                    width: detailView.width
                    spacing: 14
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Artwork { iconName: root.detail?.icon ?? "" }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            HnLabel {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                rawText: root.selected
                            }
                            HnLabel {
                                Layout.fillWidth: true
                                rawText: root.detail?.patterns ?? ""
                                color: HoloniightPalette.textSecondary
                                role: HnTypographyRole.Caption
                                wrapMode: Text.Wrap
                            }
                        }
                        Controls.Button {
                            text: qsTr("Edit type")
                            onClicked: root.showEditor(false)
                        }
                    }
                    HnLabel {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        visible: !!root.detail?.conflicts
                        color: HoloniightPalette.warning
                        rawText: qsTr("Also matches %1").arg(root.detail?.conflicts ?? "")
                    }
                    HnSeparator { Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true
                        HnLabel {
                            Layout.fillWidth: true
                            role: HnTypographyRole.Subheading
                            rawText: qsTr("Default app")
                        }
                        Controls.ToolButton {
                            id: manage
                            checkable: true
                            visible: !!root.detail?.apps.length
                            text: checked ? qsTr("Finish managing") : qsTr("Manage apps")
                        }
                        Controls.Button {
                            visible: !!root.detail?.appOverride
                            text: qsTr("Reset apps")
                            onClicked: root.editModel.resetApps(root.selected)
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: root.detail?.apps ?? []
                            delegate: RowLayout {
                                id: choice
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 10
                                Artwork {
                                    application: true
                                    iconName: choice.modelData.icon
                                }
                                Controls.RadioButton {
                                    Layout.fillWidth: true
                                    visible: !manage.checked
                                    text: choice.modelData.name
                                    Accessible.description: choice.modelData.id
                                    checked: root.detail?.defaultId === choice.modelData.id
                                    enabled: choice.modelData.available
                                    onClicked: root.editModel.setDefault(root.selected, choice.modelData.id)
                                }
                                HnLabel {
                                    visible: manage.checked
                                    Layout.fillWidth: true
                                    rawText: choice.modelData.name
                                    elide: Text.ElideRight
                                }
                                Controls.Button {
                                    visible: manage.checked
                                    text: qsTr("Remove")
                                    Accessible.name: qsTr("Remove %1").arg(choice.modelData.name)
                                    onClicked: root.editModel.associate(root.selected, choice.modelData.id, false)
                                }
                            }
                        }
                        HnLabel {
                            visible: !(root.detail?.apps.length)
                            rawText: root.detail?.app ?? ""
                            color: HoloniightPalette.textSecondary
                        }
                    }
                    Controls.Button {
                        text: manage.checked ? qsTr("Add app…") : qsTr("Choose another app…")
                        onClicked: {
                            appSearch.clear();
                            picker.open();
                            appSearch.forceActiveFocus();
                        }
                    }
                    HnSeparator { Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true
                        Controls.ToolButton {
                            id: rules
                            checkable: true
                            text: checked ? qsTr("Hide detection rules") : qsTr("Show detection rules")
                        }
                        Item { Layout.fillWidth: true }
                        Controls.Button {
                            visible: !!root.detail?.custom
                            text: qsTr("Reset file type")
                            onClicked: {
                                root.editModel.resetType(root.selected);
                                if (!root.detail)
                                    settings.close();
                            }
                        }
                    }
                    HnLabel {
                        visible: rules.checked
                        Layout.fillWidth: true
                        wrapMode: Text.WrapAnywhere
                        rawText: root.detail?.magic || qsTr("No content detection rules")
                    }
                }
            }
        }
    }

    SettingsDialog {
        id: picker
        title: qsTr("Choose an app")
        width: Math.min(480, root.width)
        height: Math.min(560, root.height)
        footerActions: [
            Controls.Button {
                text: qsTr("Add app")
                visible: manage.checked
                highlighted: true
                enabled: apps.currentIndex >= 0 && apps.currentIndex < apps.count
                onClicked: {
                    root.editModel.associate(root.selected, apps.model[apps.currentIndex].id, true);
                    picker.close();
                }
            },
            Controls.Button {
                visible: !manage.checked
                text: qsTr("Set as default")
                highlighted: true
                enabled: apps.currentIndex >= 0 && apps.currentIndex < apps.count
                onClicked: {
                    root.editModel.setDefault(root.selected, apps.model[apps.currentIndex].id);
                    picker.close();
                }
            }
        ]
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            HnSearchField {
                id: appSearch
                Layout.fillWidth: true
                placeholderText: qsTr("Search installed apps")
                Accessible.name: placeholderText
                KeyNavigation.down: apps
            }
            ListView {
                id: apps
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.editModel.applications.filter(app => app.name.toLowerCase().includes(appSearch.text.trim().toLowerCase())
                    && !root.detail?.apps.some(choice => choice.id === app.id))
                onModelChanged: currentIndex = -1
                activeFocusOnTab: true
                keyNavigationEnabled: true
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
                delegate: HnListDelegate {
                    id: appRow
                    required property var modelData
                    required property int index
                    width: apps.width
                    title: modelData.name
                    Accessible.description: modelData.id
                    leadingContentAlignment: Qt.AlignVCenter
                    leadingContent: Artwork {
                        application: true
                        iconName: appRow.modelData.icon
                    }
                    onClicked: apps.currentIndex = index
                }
                HnLabel {
                    anchors.centerIn: parent
                    visible: !apps.count
                    rawText: qsTr("No matching apps")
                }
            }
        }
    }

    SettingsDialog {
        id: editor
        property bool creating: false
        property string message: ""
        width: Math.min(480, root.width)
        title: creating ? qsTr("Add file type") : qsTr("Edit file type")
        footerActions: Controls.Button {
            text: qsTr("Apply")
            highlighted: true
            onClicked: {
                editor.message = root.editModel.edit(mimeName.text, description.text, iconName.text,
                                                     patterns.text, editor.creating);
                if (!editor.message) {
                    editor.close();
                    if (editor.creating) {
                        scope.currentIndex = 2;
                        search.clear();
                        root.openType(mimeName.text);
                    }
                }
            }
        }
        ColumnLayout {
            width: editor.availableWidth
            spacing: 8
            HnLabel { rawText: qsTr("MIME name") }
            Controls.TextField {
                id: mimeName
                Layout.fillWidth: true
                readOnly: !editor.creating
                placeholderText: "application/x-example"
            }
            HnLabel { rawText: qsTr("Description") }
            Controls.TextField { id: description; Layout.fillWidth: true }
            HnLabel { rawText: qsTr("Filename patterns") }
            Controls.TextField {
                id: patterns
                Layout.fillWidth: true
                placeholderText: "*.example *.ex"
            }
            HnLabel { rawText: qsTr("Icon name") }
            Controls.TextField { id: iconName; Layout.fillWidth: true }
            HnLabel {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                visible: !!editor.message
                color: HoloniightPalette.error
                rawText: editor.message
            }
        }
    }
}
