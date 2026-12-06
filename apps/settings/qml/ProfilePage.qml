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

    padding: HnMetrics.internalSpacing(HnControlSize.Normal)
    contentWidth: availableWidth

    Dialogs.FileDialog {
        id: avatarDialog
        title: qsTr("Choose an avatar")
        nameFilters: [qsTr("PNG and JPEG images (*.png *.jpg *.jpeg *.PNG *.JPG *.JPEG)")]
        onAccepted: root.profileModel.selectAvatar(selectedFile)
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: HnMetrics.internalSpacing(HnControlSize.Normal)
        enabled: root.profileModel.available

        HnLabel { rawText: qsTr("Username") }
        Controls.TextField {
            Accessible.name: qsTr("Username")
            Layout.fillWidth: true
            readOnly: true
            text: root.profileModel.userName
        }

        HnLabel { rawText: qsTr("Display name") }
        RowLayout {
            Layout.fillWidth: true

            Controls.TextField {
                Accessible.name: qsTr("Display name")
                Layout.fillWidth: true
                enabled: !root.profileModel.nameSaving
                text: root.profileModel.displayName
                onTextEdited: root.profileModel.displayName = text
            }

            Controls.Button {
                text: root.profileModel.nameSaving ? qsTr("Saving…") : qsTr("Save display name")
                enabled: root.profileModel.nameDirty && !root.profileModel.nameSaving
                onClicked: root.profileModel.saveName()
            }
        }

        HnLabel {
            Layout.fillWidth: true
            visible: rawText.length > 0
            wrapMode: Text.Wrap
            rawText: root.profileModel.nameError
        }

        HnLabel { rawText: qsTr("Avatar") }
        RowLayout {
            Layout.fillWidth: true

            Image {
                id: avatarPreview
                Layout.preferredWidth: 64
                Layout.preferredHeight: 64
                visible: status === Image.Ready
                fillMode: Image.PreserveAspectFit
                cache: false
                Component.onCompleted: source = root.profileModel.avatar

                Connections {
                    target: root.profileModel
                    function onAvatarRefreshed() {
                        avatarPreview.source = "";
                        avatarPreview.source = root.profileModel.avatar;
                    }
                }
            }

            Controls.Button {
                text: qsTr("Choose image…")
                enabled: !root.profileModel.avatarSaving
                onClicked: avatarDialog.open()
            }

            Controls.Button {
                text: root.profileModel.avatarSaving ? qsTr("Saving…") : qsTr("Save avatar")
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
    }
}
