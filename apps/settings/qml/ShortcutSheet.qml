// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

SettingsDialog {
    id: sheet
    focus: true
    width: Math.min(560, (Controls.Overlay.overlay?.width ?? 592) - 32)
    height: Math.min(implicitHeight, (Controls.Overlay.overlay?.height ?? 800) - 32)
    // Closed popups can retain their old palette across live scheme changes.
    palette: parent.palette
    default property alias body: bodyLayout.data
    property bool followEnd: false
    function scrollToEnd(): void {
        const flick = scroll.contentItem as Flickable;
        flick.contentY = Math.max(0, flick.contentHeight - flick.height);
    }
    onAboutToShow: (scroll.contentItem as Flickable).contentY = 0
    contentItem: Controls.ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        implicitHeight: bodyLayout.implicitHeight
        onAvailableHeightChanged: if (sheet.followEnd) Qt.callLater(sheet.scrollToEnd)
        onContentHeightChanged: if (sheet.followEnd) Qt.callLater(sheet.scrollToEnd)
        ColumnLayout {
            id: bodyLayout
            width: scroll.availableWidth
            spacing: (Window.window?.height ?? 800) <= 520 ? 6 : 12
            readonly property Item focusedControl: sheet.opened ? Window.activeFocusItem : null
            onFocusedControlChanged: {
                let ancestor = focusedControl;
                while (ancestor && ancestor !== bodyLayout)
                    ancestor = ancestor.parent;
                if (!ancestor)
                    return;
                const flick = scroll.contentItem as Flickable;
                const top = focusedControl.mapToItem(bodyLayout, 0, 0).y;
                flick.contentY = Math.max(0, Math.min(top, Math.max(flick.contentY, top + focusedControl.height - flick.height)));
            }
        }
    }
}
