// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls

Controls.Menu {
    id: root
    margins: 8
    width: {
        let widest = 0;
        for (let i = 0; i < count; ++i)
            widest = Math.max(widest, itemAt(i).implicitWidth);
        return Math.max(implicitWidth, Math.ceil(widest + leftPadding + rightPadding));
    }

    function showAt(anchor: Item, pointer: var): void {
        const window = anchor.Window.window;
        const point = pointer ?? anchor.mapToItem(null, anchor.width, 0);
        const left = pointer ? point.x : point.x - width;
        const below = pointer ? point.y : point.y + anchor.height + 4;
        const above = point.y - height - (pointer ? 0 : 4);
        const top = below + height <= window.height - margins ? below : above;
        popup(window.contentItem,
              Math.max(margins, Math.min(left, window.width - margins - width)),
              Math.max(margins, Math.min(top, window.height - margins - height)));
    }
}
