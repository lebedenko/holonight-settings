// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

pragma ComponentBehavior: Bound

import HolonightSettings
import Holonight.Core
import Holonight.Controls
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts

Controls.ScrollView {
    id: root

    required property ProfileModel profileModel
    readonly property int rowPadding: 16
    readonly property int rowSpacing: 12
    readonly property int gap: HnMetrics.internalSpacing(HnControlSize.Normal)
    readonly property string loginName: profileModel.userName

    function restoreAvatarFocus(): void {
        changeAvatar.forceActiveFocus(Qt.TabFocusReason);
    }

    padding: 24
    contentWidth: availableWidth

    Dialogs.FileDialog {
        id: avatarFileDialog

        objectName: "avatarFileDialog"
        title: qsTr("Choose an avatar")
        nameFilters: [qsTr("PNG and JPEG images (*.png *.jpg *.jpeg *.PNG *.JPG *.JPEG)")]
        onAccepted: {
            root.profileModel.selectAvatar(selectedFile);
            Qt.callLater(root.restoreAvatarFocus);
        }
        onRejected: Qt.callLater(root.restoreAvatarFocus)
    }

    Controls.Dialog {
        id: avatarPicker

        objectName: "avatarPicker"
        property var avatars: []
        property bool browseFiles: false

        title: qsTr("Change Avatar")
        width: Math.min(440, root.width)
        anchors.centerIn: Controls.Overlay.overlay
        modal: true
        focus: true
        standardButtons: Controls.Dialog.Cancel
        closePolicy: Controls.Popup.CloseOnEscape
        onOpened: {
            if (avatarGrid.count > 0) {
                avatarGrid.currentIndex = 0;
                avatarGrid.forceActiveFocus();
            } else {
                openFiles.forceActiveFocus();
            }
        }
        onClosed: {
            root.restoreAvatarFocus();
            if (browseFiles) {
                browseFiles = false;
                avatarFileDialog.open();
            }
        }

        contentItem: ColumnLayout {
            spacing: root.gap

            HnLabel {
                visible: avatarGrid.count === 0
                rawText: qsTr("No installed avatars found.")
            }

            GridView {
                id: avatarGrid

                objectName: "avatarGrid"
                function choose(file: url): void {
                    root.profileModel.selectAvatar(file);
                    avatarPicker.close();
                }

                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 3 * cellHeight)
                visible: count > 0
                clip: true
                cellWidth: 80
                cellHeight: 80
                model: avatarPicker.avatars
                keyNavigationEnabled: true
                activeFocusOnTab: visible
                Accessible.name: qsTr("Installed avatars")

                Keys.onReturnPressed: if (currentIndex >= 0)
                    choose(avatarPicker.avatars[currentIndex])
                Keys.onEnterPressed: if (currentIndex >= 0)
                    choose(avatarPicker.avatars[currentIndex])
                Keys.onSpacePressed: if (currentIndex >= 0)
                    choose(avatarPicker.avatars[currentIndex])

                Controls.ScrollBar.vertical: Controls.ScrollBar {}

                delegate: Controls.Button {
                    id: avatarChoice

                    required property url modelData
                    required property int index
                    readonly property bool current: avatarChoice.GridView.isCurrentItem

                    width: 72
                    height: 72
                    focusPolicy: Qt.ClickFocus
                    highlighted: current && avatarGrid.activeFocus
                    Accessible.name: qsTr("Avatar %1").arg(index + 1)
                    onClicked: avatarGrid.choose(modelData)

                    contentItem: Image {
                        source: avatarChoice.modelData
                        sourceSize.width: 72
                        sourceSize.height: 72
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                }
            }

            Controls.Button {
                id: openFiles

                objectName: "openFiles"
                text: qsTr("Open Files…")
                onClicked: {
                    avatarPicker.browseFiles = true;
                    avatarPicker.close();
                }
            }
        }
    }

    Controls.Dialog {
        id: nameDialog

        objectName: "nameDialog"
        property bool submitted: false

        function submit(): void {
            if (!root.profileModel.available || root.profileModel.nameSaving)
                return;
            submitted = true;
            root.profileModel.saveName(nameField.text);
        }

        title: qsTr("Edit Display Name")
        width: Math.min(440, root.width)
        anchors.centerIn: Controls.Overlay.overlay
        modal: true
        focus: true
        closePolicy: root.profileModel.nameSaving ? Controls.Popup.NoAutoClose : Controls.Popup.CloseOnEscape
        onAboutToShow: {
            submitted = false;
            nameField.text = root.profileModel.displayName;
        }
        onOpened: nameField.forceActiveFocus(Qt.TabFocusReason)
        onClosed: changeName.forceActiveFocus(Qt.TabFocusReason)

        Connections {
            target: root.profileModel
            function onChanged() {
                if (nameDialog.visible && nameDialog.submitted && !root.profileModel.nameSaving
                        && !root.profileModel.nameError)
                    nameDialog.close();
            }
        }

        contentItem: ColumnLayout {
            spacing: root.gap

            Controls.TextField {
                id: nameField

                objectName: "nameField"
                Layout.fillWidth: true
                Accessible.name: qsTr("Display Name")
                readOnly: root.profileModel.nameSaving
                onAccepted: nameDialog.submit()
            }

            HnLabel {
                Layout.fillWidth: true
                visible: rawText.length > 0
                wrapMode: Text.Wrap
                rawText: nameDialog.submitted ? root.profileModel.nameError : ""
                Accessible.role: Accessible.AlertMessage
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight

                Controls.Button {
                    text: qsTr("Cancel")
                    enabled: !root.profileModel.nameSaving
                    onClicked: nameDialog.close()
                }

                Controls.Button {
                    text: root.profileModel.nameSaving ? qsTr("Saving…") : qsTr("Save")
                    enabled: root.profileModel.available && !root.profileModel.nameSaving
                    onClicked: nameDialog.submit()
                }
            }
        }
    }

    PasswordChangeController {
        id: passwordChange

        onChanged: if (passwordField.enabled && passwordDialog.opened)
            passwordField.forceActiveFocus()
    }

    Controls.Dialog {
        id: passwordDialog

        objectName: "passwordDialog"
        function submit(): void {
            passwordChange.submit(passwordField.text);
            passwordField.clear();
        }

        title: qsTr("Change Password")
        width: Math.min(440, root.width)
        anchors.centerIn: Controls.Overlay.overlay
        modal: true
        focus: true
        closePolicy: Controls.Popup.CloseOnEscape
        onOpened: {
            if (passwordField.enabled)
                passwordField.forceActiveFocus();
        }
        onAboutToHide: {
            passwordField.clear();
            passwordChange.cancel();
        }
        onClosed: changePassword.forceActiveFocus(Qt.TabFocusReason)

        contentItem: ColumnLayout {
            spacing: root.gap

            HnLabel {
                Layout.fillWidth: true
                visible: rawText.length > 0
                wrapMode: Text.Wrap
                rawText: passwordChange.message.length > 0 ? passwordChange.message
                    : passwordChange.prompt === PasswordChangeController.None ? qsTr("Waiting for the system password tool…") : ""
                Accessible.role: Accessible.AlertMessage
            }

            HnLabel {
                visible: passwordField.enabled
                rawText: passwordField.promptText
            }

            Controls.TextField {
                id: passwordField

                objectName: "passwordField"
                readonly property string promptText: {
                    switch (passwordChange.prompt) {
                    case PasswordChangeController.CurrentPassword: return qsTr("Current password");
                    case PasswordChangeController.NewPassword: return qsTr("New password");
                    case PasswordChangeController.ConfirmPassword: return qsTr("Confirm new password");
                    default: return "";
                    }
                }

                Layout.fillWidth: true
                visible: enabled
                enabled: passwordChange.prompt !== PasswordChangeController.None
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                Accessible.name: promptText
                onAccepted: passwordDialog.submit()
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight

                Controls.Button {
                    text: qsTr("Continue")
                    visible: passwordField.enabled
                    onClicked: passwordDialog.submit()
                }

                Controls.Button {
                    text: passwordChange.active ? qsTr("Cancel") : qsTr("Close")
                    onClicked: passwordDialog.close()
                }
            }
        }
    }

    component ProfileCard: Rectangle {
        radius: 12
        color: HoloniightPalette.surfaceElevated
        border.color: HoloniightPalette.borderPassive
        border.width: 1
    }

    component ProfileRowContent: RowLayout {
        id: row

        required property string title
        property string value
        property string iconName
        property bool actionable: false

        spacing: root.rowSpacing

        HnIcon {
            visible: row.iconName.length > 0
            name: row.iconName
            size: 20
            iconState: HnIcon.Muted
        }

        HnLabel {
            visible: row.iconName.length === 0
            Layout.minimumWidth: 20
            horizontalAlignment: Text.AlignHCenter
            rawText: "@"
            color: HoloniightPalette.textMuted
            font.pointSize: 14
            Accessible.ignored: true
        }

        HnLabel {
            Layout.maximumWidth: row.width / 2
            rawText: row.title
            elide: Text.ElideRight
        }

        HnLabel {
            Layout.fillWidth: true
            rawText: row.value
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            color: HoloniightPalette.textSecondary
        }

        Item {
            Layout.preferredWidth: 14
            Layout.preferredHeight: 14

            HnIcon {
                visible: row.actionable
                anchors.centerIn: parent
                name: "go-next-symbolic"
                size: 14
                iconState: HnIcon.Muted
            }
        }
    }

    component ProfileActionRow: Controls.Button {
        id: action

        required property string iconName
        property string value

        implicitHeight: Math.max(46, implicitContentHeight + topPadding + bottomPadding)
        leftPadding: root.rowPadding
        rightPadding: root.rowPadding
        topPadding: 8
        bottomPadding: 8
        focusPolicy: Qt.StrongFocus
        Accessible.name: text
        Accessible.description: value
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()

        background: Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: 10
            color: action.hovered || action.down ? HoloniightPalette.surfaceHover : "transparent"
            border.width: action.visualFocus ? 2 : 0
            border.color: HoloniightPalette.borderFocus
        }

        contentItem: ProfileRowContent {
            title: action.text
            value: action.value
            iconName: action.iconName
            actionable: true
            opacity: action.enabled ? 1 : 0.55
            Accessible.ignored: true
        }
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: 20
        enabled: root.profileModel.available

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: root.gap
            Layout.bottomMargin: root.gap
            spacing: 18

            Controls.Button {
                id: changeAvatar

                objectName: "changeAvatar"
                Layout.preferredWidth: 100
                Layout.preferredHeight: 100
                leftPadding: 3
                rightPadding: 3
                topPadding: 3
                bottomPadding: 3
                enabled: !root.profileModel.avatarSaving
                focusPolicy: Qt.StrongFocus
                Accessible.name: qsTr("Change Avatar")
                Controls.ToolTip.visible: hovered || activeFocus
                Controls.ToolTip.text: Accessible.name
                onClicked: {
                    avatarPicker.avatars = root.profileModel.installedAvatars();
                    avatarPicker.open();
                }

                background: Rectangle {
                    radius: width / 2
                    color: HoloniightPalette.surfaceElevated
                    border.width: changeAvatar.visualFocus || changeAvatar.hovered ? 3 : 2
                    border.color: HoloniightPalette.borderFocus
                }

                contentItem: Item {
                    HnLabel {
                        anchors.centerIn: parent
                        visible: !root.profileModel.hasAvatar
                        rawText: root.loginName.charAt(0).toUpperCase()
                        font.pointSize: 26
                        font.bold: true
                    }

                    ProfileAvatar {
                        anchors.fill: parent
                        profile: root.profileModel
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        width: 34
                        height: width
                        radius: width / 2
                        color: HoloniightPalette.surfaceElevated
                        border.width: 2
                        border.color: HoloniightPalette.borderFocus

                        Canvas {
                            anchors.centerIn: parent
                            width: 20
                            height: 20

                            readonly property color iconColor: HoloniightPalette.textPrimary
                            onIconColorChanged: requestPaint()
                            onPaint: {
                                const context = getContext("2d");
                                context.reset();
                                context.strokeStyle = iconColor;
                                context.lineWidth = 1.6;
                                context.lineJoin = "round";
                                context.beginPath();
                                context.moveTo(2, 6);
                                context.lineTo(6, 6);
                                context.lineTo(8, 3);
                                context.lineTo(12, 3);
                                context.lineTo(14, 6);
                                context.lineTo(18, 6);
                                context.lineTo(18, 17);
                                context.lineTo(2, 17);
                                context.closePath();
                                context.stroke();
                                context.beginPath();
                                context.arc(10, 11, 3, 0, 2 * Math.PI);
                                context.stroke();
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                HnLabel {
                    Layout.fillWidth: true
                    rawText: root.profileModel.displayName || root.loginName
                    elide: Text.ElideRight
                    font.pointSize: 23
                    font.bold: true
                }

                HnLabel {
                    Layout.fillWidth: true
                    rawText: root.loginName.length > 0 ? "@" + root.loginName : ""
                    elide: Text.ElideRight
                    color: HoloniightPalette.textMuted
                    font.pointSize: 11
                }
            }

            Controls.Button {
                objectName: "saveAvatar"
                text: root.profileModel.avatarSaving ? qsTr("Saving…") : qsTr("Save Avatar")
                visible: root.profileModel.avatarDirty || root.profileModel.avatarSaving
                enabled: root.profileModel.avatarDirty && !root.profileModel.avatarSaving
                onClicked: root.profileModel.saveAvatar()
            }
        }

        HnLabel {
            Layout.fillWidth: true
            visible: rawText.length > 0
            wrapMode: Text.Wrap
            rawText: root.profileModel.avatarError
        }

        ProfileCard {
            Layout.fillWidth: true
            implicitHeight: profileRows.implicitHeight + 2

            ColumnLayout {
                id: profileRows

                anchors.fill: parent
                anchors.margins: 1
                spacing: 0

                ProfileActionRow {
                    id: changeName

                    objectName: "changeName"
                    Layout.fillWidth: true
                    text: qsTr("Display Name")
                    value: root.profileModel.displayName
                    iconName: "avatar-default-symbolic"
                    onClicked: nameDialog.open()
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: root.rowPadding + 20 + root.rowSpacing
                    Layout.rightMargin: root.rowPadding
                    implicitHeight: 1
                    color: HoloniightPalette.borderPassive
                }

                Item {
                    objectName: "usernameRow"
                    Layout.fillWidth: true
                    implicitHeight: Math.max(46, usernameContent.implicitHeight + 16)

                    ProfileRowContent {
                        id: usernameContent

                        anchors.fill: parent
                        anchors.leftMargin: root.rowPadding
                        anchors.rightMargin: root.rowPadding
                        title: qsTr("Username")
                        value: root.loginName.length > 0 ? "@" + root.loginName : ""
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: root.gap

            HnLabel {
                Layout.leftMargin: 2
                rawText: qsTr("Account")
                font.pointSize: 13
                font.bold: true
            }

            ProfileCard {
                Layout.fillWidth: true
                implicitHeight: changePassword.implicitHeight + 2

                ProfileActionRow {
                    id: changePassword

                    objectName: "changePassword"
                    anchors.fill: parent
                    anchors.margins: 1
                    text: qsTr("Password")
                    iconName: "system-lock-screen-symbolic"
                    enabled: root.profileModel.localAccount
                    onClicked: {
                        if (!passwordChange.active) {
                            passwordChange.start();
                            passwordDialog.open();
                        }
                    }
                }
            }

            HnLabel {
                Layout.fillWidth: true
                visible: !passwordDialog.visible && !passwordChange.active && rawText.length > 0
                wrapMode: Text.Wrap
                rawText: passwordChange.message
            }
        }
    }
}
