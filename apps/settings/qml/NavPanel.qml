pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

Item {
    id: root

    required property string currentPage

    property bool searchEnabled: false
    readonly property string query: searchEnabled ? search.text.trim().toLowerCase() : ""
    readonly property var results: query ? pages.filter(page => page.label.toLowerCase().includes(query)) : pages

    property bool headerVisible: true
    property int sectionIndex: -1
    property string sectionTitle
    property bool profileAvailable: false
    property bool displaysAvailable: false
    property string applicationName: qsTr("Settings")

    signal pageRequested(string pageKey)

    property var pages: [
        {key: "appearance",    label: qsTr("Appearance"),    icon: "appearance"},
        {key: "bar",           label: qsTr("Bar"),           icon: "bar"},
        {key: "sidebar",       label: qsTr("Sidebar"),       icon: "sidebar"},
        {key: "launcher",      label: qsTr("Launcher"),      icon: "launcher"},
        {key: "weather",       label: qsTr("Weather"),       icon: "weather"},
        {key: "notifications", label: qsTr("Notifications"), icon: "notifications"},
        {key: "calendar",      label: qsTr("Calendar"),      icon: "calendar"},
        {key: "bluetooth",     label: qsTr("Bluetooth"),     icon: "bluetooth"},
        {key: "audio",         label: qsTr("Audio"),         icon: "audio"},
        {key: "workspaces",    label: qsTr("Workspaces"),    icon: "workspaces"},
        {key: "keybindings",   label: qsTr("Keyboard"),   icon: "keybindings"},
        {key: "shortcuts",     label: qsTr("Shortcuts"),  icon: "keybindings"},
        {key: "integrations",  label: qsTr("Integrations"),  icon: "integrations"},
        {key: "fileTypes", label: qsTr("File Types & Default Apps"), iconSource: "qrc:/HolonightSettings/wallpaper-navigation/folder.svg"},
        {key: "trash",         label: qsTr("Trash"),         icon: "trash"},
        {key: "advanced",      label: qsTr("Advanced"),      icon: "advanced"},
        {key: "about",         label: qsTr("About"),         icon: "about"}
    ].concat(root.displaysAvailable ? [{key: "displays", label: qsTr("Displays"), icon: ""}] : [])
     .concat(root.profileAvailable ? [{key: "profile", label: qsTr("Profile"), icon: ""}] : [])
    readonly property int currentPageIndex: {
        for (let pageIndex = 0; pageIndex < root.pages.length; ++pageIndex) {
            if (root.pages[pageIndex].key === root.currentPage)
                return pageIndex
        }
        return -1
    }
    readonly property string currentPageTitle: currentPageIndex >= 0 ? pages[currentPageIndex].label : ""
    readonly property Item appTitleItem: navHeader.contentItem as Item
    readonly property real minimumContentWidth: appTitleItem
                                                ? appTitleItem.implicitWidth + navHeader.horizontalPadding * 2
                                                : 0

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        HnHeaderBar {
            id: navHeader
            visible: root.headerVisible

            objectName: "settingsNavHeader"
            Layout.fillWidth: true
            dividerVisible: false
            content: HnAppTitle {
                id: appTitle

                objectName: "settingsAppTitle"
                applicationName: root.applicationName
                iconSource: "qrc:/HolonightSettings/holonight-settings.svg"
                iconTinted: false
            }
        }

        HnSearchField {
            id: search
            objectName: "settingsSearch"
            visible: root.searchEnabled
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 12
            sizeRole: HnControlSize.Large
            placeholderText: qsTr("Search settings…")
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onEscapePressed: clear()
            onAccepted: {
                if (list.currentIndex >= 0)
                    root.pageRequested(root.results[list.currentIndex].key)
            }
        }

        HnLabel {
            visible: root.searchEnabled && !list.count
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 20
            rawText: qsTr("No matching settings")
            color: HoloniightPalette.textMuted
        }

        ListView {
            id: list
            objectName: "navPageList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 8
            Layout.topMargin: 16
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            spacing: 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.results
            currentIndex: root.query ? (count ? 0 : -1) : root.currentPageIndex
            Keys.onReturnPressed: event => {
                event.accepted = root.searchEnabled && currentIndex >= 0
                if (event.accepted)
                    root.pageRequested(root.results[currentIndex].key)
            }
            Keys.onEscapePressed: event => {
                event.accepted = root.searchEnabled
                if (event.accepted)
                    search.clear()
            }

            delegate: HnNavigationDelegate {
                id: navDelegate
                required property int index
                required property var modelData

                objectName: "navDelegate-" + navDelegate.modelData.key
                width: ListView.view.width
                currentItemSelects: false
                keyboardCursor: ListView.isCurrentItem && root.HnInputInteraction.keyboardInput
                                && (list.activeFocus || (root.searchEnabled && search.activeFocus))
                leftPadding: root.searchEnabled ? 16 : padding
                sizeRole: HnControlSize.Large
                readonly property bool startsSection: index === root.sectionIndex
                readonly property real sectionHeight: startsSection ? sectionLabel.implicitHeight + 32 : 0
                containmentMask: startsSection ? background : null
                topInset: sectionHeight
                topPadding: padding + sectionHeight
                HnLabel {
                    id: sectionLabel
                    visible: navDelegate.startsSection
                    x: navDelegate.padding
                    y: 22
                    rawText: root.sectionTitle
                    color: HoloniightPalette.textMuted
                    role: HnTypographyRole.Caption
                    Rectangle {
                        y: -12
                        width: navDelegate.width - 2 * navDelegate.padding
                        height: 1
                        color: HoloniightPalette.borderPassive
                    }
                }
                title: navDelegate.modelData.label
                checked: root.currentPage === navDelegate.modelData.key
                leadingContent: navDelegate.modelData.iconSource || navDelegate.modelData.icon ? navigationIcon : null
                Component {
                    id: navigationIcon
                    HnIcon {
                        source: navDelegate.modelData.iconSource || "qrc:/HolonightSettings/settings-navigation/" + navDelegate.modelData.icon + ".svg"
                        rendering: HnIcon.Semantic
                        size: HnMetrics.iconSize(navDelegate.resolvedSizeRole)
                        normalColor: navDelegate.contentForeground
                    }
                }
                onClicked: root.pageRequested(navDelegate.modelData.key)
            }
        }
    }
}
