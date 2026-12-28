// SPDX-License-Identifier: GPL-3.0-or-later
function format(combinations, spoken) {
    function keyName(key) {
        if (/^[a-z]$/.test(key))
            return key.toUpperCase();
        switch (key) {
        case "space": return qsTr("Space");
        case "BackSpace": return qsTr("Backspace");
        case "Page_Up": return qsTr("Page Up");
        case "Page_Down": return qsTr("Page Down");
        case "Caps_Lock": return qsTr("Caps Lock");
        case "Num_Lock": return qsTr("Num Lock");
        case "Scroll_Lock": return qsTr("Scroll Lock");
        default: return key;
        }
    }
    return combinations.map(combo => combo.split("+").map(keyName).join(spoken ? qsTr(" plus ") : "+"))
                       .join(spoken ? qsTr(" or ") : " / ");
}

function gridCombination(combo) {
    const parts = combo.split("+");
    const key = parts.pop();
    const modifiers = parts.sort().join("+");
    if (modifiers === "Alt+Ctrl+Shift+Super")
        return "Hyper+" + key;
    if (modifiers === "Alt+Ctrl+Shift")
        return "Meh+" + key;
    return combo;
}
