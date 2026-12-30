import HolonightSettings
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

Item {
    id: root
    signal pageRequested(string key)

    required property SettingsSessionContext sessionContext
    required property AppearanceEditModel appearanceModel
    required property ShellSettingsEditModel shellModel
    required property SettingsSaveCoordinator saveCoordinator
    required property AppearanceAdapterClient appearanceAdapter
    required property BluetoothController bluetoothController
    required property AudioController audioController
    required property string currentPage
    required property string currentPageTitle
    property ProfileModel profileModel
    property DisplayArrangementModel displays
    property WallpaperController wallpaperController: null
    readonly property QtObject shortcutExpansion: QtObject {
        property var groups: ({ shell: true, app: true })
    }
    property bool ready: false
    property string displayedPage: ""
    property int displayedPageIndex: -1
    property string pendingPage: ""
    property int transitionDirection: 1

    function pageSource(pageKey) {
        switch (pageKey) {
        case "appearance":
            return Qt.resolvedUrl("AppearancePage.qml");
        case "keybindings":
            return Qt.resolvedUrl("KeyboardPage.qml");
        case "shortcuts":
            return Qt.resolvedUrl("ShortcutsPage.qml");
        case "bar":
            return Qt.resolvedUrl("BarPage.qml");
        case "notifications":
            return Qt.resolvedUrl("NotificationsPage.qml");
        case "calendar":
            return Qt.resolvedUrl("CalendarPage.qml");
        case "weather":
            return Qt.resolvedUrl("WeatherPage.qml");
        case "integrations":
            return Qt.resolvedUrl("IntegrationsPage.qml");
        case "bluetooth":
            return Qt.resolvedUrl("BluetoothPage.qml");
        case "displays":
            return Qt.resolvedUrl("DisplaysPage.qml");
        case "audio":
            return Qt.resolvedUrl("AudioPage.qml");
        case "profile":
            return Qt.resolvedUrl("ProfilePage.qml");
        case "fileTypes":
            return Qt.resolvedUrl("FileTypesPage.qml");
        case "trash":
            return Qt.resolvedUrl("TrashPage.qml");
        default:
            return Qt.resolvedUrl("PlaceholderPage.qml");
        }
    }

    function pageIndex(pageKey) {
        const pageKeys = ["appearance", "bar", "sidebar", "launcher", "weather", "notifications", "calendar", "bluetooth", "audio", "workspaces", "keybindings", "shortcuts", "integrations", "fileTypes", "trash", "advanced", "about", "displays", "profile"];
        return pageKeys.indexOf(pageKey);
    }

    function pageProperties(pageKey) {
        const properties = {
            "objectName": "contentPage-" + pageKey
        };
        if (pageKey === "appearance") {
            properties.editModel = root.appearanceModel;
            properties.titlebar = root.sessionContext.compositor === "labwc" ? root.saveCoordinator.titlebar : null;
            properties.saveCoordinator = root.saveCoordinator;
            properties.wallpaperController = root.wallpaperController;
        }
        else if (pageKey === "shortcuts") {
            properties.editor = root.saveCoordinator.shortcuts;
            properties.expansion = root.shortcutExpansion;
        }
        else if (pageKey === "keybindings") {
            properties.editModel = root.shellModel;
            properties.keyboard = root.saveCoordinator.keyboard;
        } else if (pageKey === "bar" || pageKey === "weather")
            properties.editModel = root.shellModel;
        else if (pageKey === "integrations") {
            properties.appearanceModel = root.appearanceModel;
            properties.saveCoordinator = root.saveCoordinator;
            properties.adapter = root.appearanceAdapter;
        } else if (pageKey === "audio") {
            properties.audioController = root.audioController
            properties.initialTab = root.requestedAudioTab
            root.requestedAudioTab = 0
        }

        if (pageKey === "calendar") {
            properties.editModel = root.shellModel;
            properties.calendar = root.saveCoordinator.calendar;
        }
        if (pageKey === "displays")
            properties.arrangement = root.displays;

        if (pageKey === "profile")
            properties.profileModel = root.profileModel;

        if (pageKey === "fileTypes")
            properties.editModel = root.saveCoordinator.fileTypes;
        if (pageKey === "trash")
            properties.editModel = root.saveCoordinator.trash;

        if (pageKey === "bluetooth")
            properties.bluetoothController = root.bluetoothController;

        if (pageKey === "bar") {
            properties.sessionContext = root.sessionContext;
            properties.openWeather = () => root.pageRequested("weather");
        }

        return properties;
    }

    property int requestedAudioTab: 0
    function requestAudioTab(tab) {
        requestedAudioTab = tab
        if (displayedPage === "audio" && contentStack.currentItem) {
            (contentStack.currentItem as AudioPage).selectTab(tab)
            requestedAudioTab = 0
        }
    }

    function showPage(pageKey) {
        if (!root.ready)
            return ;

        const pageIndex = root.pageIndex(pageKey);
        if (pageIndex < 0)
            return ;

        if (contentStack.busy) {
            if (pageKey === root.displayedPage)
                root.pendingPage = "";
            else
                root.pendingPage = pageKey;
            return ;
        }
        if (pageKey === root.displayedPage)
            return ;

        root.transitionDirection = pageIndex > root.displayedPageIndex ? 1 : -1;
        root.displayedPage = pageKey;
        root.displayedPageIndex = pageIndex;
        contentStack.replace(root.pageSource(pageKey), root.pageProperties(pageKey), Controls.StackView.Transition);
    }

    clip: true
    onCurrentPageChanged: root.showPage(root.currentPage)
    Component.onCompleted: {
        contentStack.push(root.pageSource(root.currentPage), root.pageProperties(root.currentPage), Controls.StackView.Immediate);
        root.displayedPage = root.currentPage;
        root.displayedPageIndex = root.pageIndex(root.currentPage);
        root.ready = true;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        HnHeaderBar {
            objectName: "settingsContentHeader"
            visible: root.displayedPage !== "bluetooth"
            Layout.fillWidth: true
            content: HnPanelHeader {
                objectName: "settingsContentHeaderTitle"
                title: root.currentPageTitle
                dividerVisible: false
                trailingContent: root.displayedPage === "shortcuts" ? resetButton : null
                Component {
                    id: resetButton
                    Controls.Button {
                        objectName: "resetShortcutProfile"
                        text: qsTr("Reset profile")
                        enabled: root.saveCoordinator.shortcuts.managed && !contentStack.busy
                        onClicked: (contentStack.currentItem as ShortcutsPage).confirmReset()
                    }
                }
            }
        }

        Controls.StackView {
            id: contentStack

            objectName: "settingsContentStack"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            onBusyChanged: {
                if (contentStack.busy)
                    return ;

                if (contentStack.currentItem) {
                    contentStack.currentItem.y = 0;
                    contentStack.currentItem.opacity = 1;
                }
                if (root.pendingPage === "")
                    return ;

                const nextPage = root.pendingPage;
                root.pendingPage = "";
                root.showPage(nextPage);
            }

            replaceEnter: Transition {
                YAnimator {
                    from: root.transitionDirection * 8
                    to: 0
                    duration: 160
                    easing.type: Easing.OutCubic
                }

                OpacityAnimator {
                    from: 0
                    to: 1
                    duration: 160
                    easing.type: Easing.OutCubic
                }

            }

            replaceExit: Transition {
                YAnimator {
                    from: 0
                    to: root.transitionDirection * -4
                    duration: 100
                    easing.type: Easing.InCubic
                }

                OpacityAnimator {
                    from: 1
                    to: 0
                    duration: 100
                    easing.type: Easing.InCubic
                }

            }

        }
    }
}
