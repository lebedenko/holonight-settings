// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

Controls.Dialog {
    id: dialog
    property string dismissText: qsTr("Cancel")
    property alias footerActions: buttons.data
    signal dismissClicked()

    modal: true
    padding: 20
    anchors.centerIn: Controls.Overlay.overlay

    background: HnSurfaceFrame {
        surfaceRole: HnSurfaceRole.Popup
        fillColor: HoloniightPalette.surfaceRaised
        borderColor: HoloniightPalette.borderFocus
    }

    header: Item {
        implicitHeight: 56

        HnLabel {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            verticalAlignment: Text.AlignVCenter
            role: HnTypographyRole.Title
            rawText: dialog.title
        }
    }

    footer: Item {
        implicitHeight: 64

        RowLayout {
            id: buttons
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.bottomMargin: 12
            spacing: 8

            Item {
                Layout.fillWidth: true
            }

            Controls.Button {
                text: dialog.dismissText
                onClicked: {
                    dialog.dismissClicked();
                    dialog.reject();
                }
            }
        }
    }
}
