import Holonight.Controls
import Holonight.Core
import HolonightSettings
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import "PreviewPanel"

HnApplicationWindow {
    id: root

    required property SettingsSessionContext sessionContext
    required property AppearanceEditModel appearanceModel
    required property ShellSettingsEditModel shellModel
    required property SettingsSaveCoordinator saveCoordinator
    required property AppearanceAdapterClient appearanceAdapter
    required property ShellStatusService shellStatus
    required property BluetoothController bluetoothController
    required property AudioController audioController
    required property string appVersion
    property WallpaperController wallpaperController: null
    property string currentPage: "appearance"

    onCurrentPageChanged: bluetoothController.setActive(root.visible && root.visibility !== Window.Minimized && currentPage === "bluetooth")
    onVisibleChanged: bluetoothController.setActive(root.visible && root.visibility !== Window.Minimized && currentPage === "bluetooth")
    onVisibilityChanged: bluetoothController.setActive(root.visible && root.visibility !== Window.Minimized && currentPage === "bluetooth")
    onClosing: bluetoothController.setActive(false)

    DisplayArrangementModel {
        id: displayModel
        onChanged: {
            if (!available && root.currentPage === "displays")
                root.currentPage = "appearance";
        }
    }

    readonly property bool showingPreview: displayModel.previewing
    onShowingPreviewChanged: Qt.callLater(fitDisplays)
    readonly property bool compactPreview: displayModel.configurable &&
        (width > screen.width || height > screen.height || width < 460 || height < 240)
    Window {
        id: confirmation
        transientParent: root
        modality: Qt.ApplicationModal
        flags: Qt.Dialog
        color: HoloniightPalette.surface
        width: actions.implicitWidth + 24
        height: actions.implicitHeight + 24
        title: qsTr("Keep display settings?")
        visible: displayModel.previewing && root.compactPreview
        onActiveChanged: if (active) compactRevert.forceActiveFocus(Qt.TabFocusReason)
        onClosing: event => {
            event.accepted = false
            displayModel.finish(false)
        }
        ColumnLayout {
            id: actions
            anchors.centerIn: parent
            HnLabel { rawText: qsTr("Reverting in %1 seconds").arg(displayModel.seconds) }
            RowLayout {
                Controls.Button {
                    id: compactRevert
                    objectName: "compactRevert"
                    text: qsTr("Revert")
                    onClicked: displayModel.finish(false)
                }
                Controls.Button {
                    objectName: "compactKeep"
                    text: qsTr("Keep")
                    onClicked: displayModel.finish(true)
                }
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: displayModel.previewing
        onActivated: displayModel.finish(false)
    }

    Controls.Dialog {
        width: Math.min(440, root.width)
        anchors.centerIn: Controls.Overlay.overlay
        onOpened: revertButton.forceActiveFocus(Qt.TabFocusReason)
        parent: Controls.Overlay.overlay
        modal: true
        focus: true
        visible: displayModel.previewing && !root.compactPreview
        closePolicy: Controls.Popup.NoAutoClose
        title: qsTr("Keep this display arrangement?")
        contentItem: ColumnLayout {
            HnLabel { rawText: qsTr("Reverting in %1 seconds").arg(displayModel.seconds) }
            RowLayout {
                Controls.Button {
                    id: revertButton
                    text: qsTr("Revert")
                    objectName: "revertArrangement"
                    onClicked: displayModel.finish(false)
                }
                Controls.Button {
                    text: qsTr("Keep")
                    objectName: "keepArrangement"
                    onClicked: displayModel.finish(true)
                }
            }
        }
    }

    ProfileModel {
        id: profile
        onChanged: {
            if (!profile.available && root.currentPage === "profile")
                root.currentPage = "appearance";
        }
    }

    visible: true
    readonly property bool editingDisplays: currentPage === "displays" && displayModel.configurable
    minimumWidth: editingDisplays ? 320 : 1244
    minimumHeight: editingDisplays ? 200 : 480
    function fitDisplays() {
        if (editingDisplays && visibility === Window.Windowed && !displayModel.previewing) {
            width = Math.min(width, screen.width)
            height = Math.min(height, screen.height - 64)
        }
    }
    onEditingDisplaysChanged: Qt.callLater(fitDisplays)
    readonly property size displaySize: Qt.size(screen.width, screen.height)
    onDisplaySizeChanged: Qt.callLater(fitDisplays)
    width: 1244
    height: 800
    title: qsTr("HoloNight Settings")

    function requestPage(pageKey: string): void {
        for (const page of navPanel.pages) {
            if (page.key === pageKey) {
                root.currentPage = pageKey;
                return;
            }
        }
    }

    color: HoloniightPalette.surface

    RowLayout {
        anchors.fill: parent
        spacing: 0

        HnSurfaceFrame {
            id: navFrame

            objectName: "settingsNavFrame"
            visible: !root.editingDisplays || root.width >= 710
            surfaceRole: HnSurfaceRole.Panel
            radiusOverride: 0
            chamferOverride: 0
            borderWidth: 0
            fillColor: HoloniightPalette.surfaceRaised
            Rectangle {
                anchors.right: parent.right
                height: parent.height
                width: 1
                color: HoloniightPalette.borderPassive
            }

            Layout.minimumWidth: 280
            Layout.preferredWidth: Math.max(288, navPanel.minimumContentWidth)
            Layout.fillWidth: false
            Layout.fillHeight: true

            NavPanel {
                id: navPanel

                objectName: "settingsNavPanel"
                anchors.fill: parent
                searchEnabled: true
                profileAvailable: profile.available
                displaysAvailable: displayModel.available
                currentPage: root.currentPage
                onPageRequested: (key) => {
                    if (key === root.currentPage)
                        return ;

                    root.currentPage = key;
                }
            }

        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Controls.Button {
                visible: !navFrame.visible
                text: qsTr("Back to Settings")
                onClicked: root.currentPage = "appearance"
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                ContentStack {
                    onPageRequested: key => root.currentPage = key
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    appearanceModel: root.appearanceModel
                    wallpaperController: root.wallpaperController
                    sessionContext: root.sessionContext
                    shellModel: root.shellModel
                    saveCoordinator: root.saveCoordinator
                    appearanceAdapter: root.appearanceAdapter
                    bluetoothController: root.bluetoothController
                    audioController: root.audioController
                    profileModel: profile
                    displays: displayModel
                    currentPage: root.currentPage
                    currentPageTitle: navPanel.currentPageTitle
                }

                HnSurfaceFrame {
                    id: previewFrame
                    objectName: "settingsPreviewFrame"
                    visible: root.currentPage !== "bluetooth" && root.currentPage !== "displays"
                             && root.currentPage !== "calendar" && root.currentPage !== "notifications"

                    surfaceRole: HnSurfaceRole.Panel
                    chamferedCornersOverride: HnCornerMask.TopLeft | HnCornerMask.BottomLeft
                    fillColor: HoloniightPalette.surfaceRaised
                    borderColor: HoloniightPalette.borderPassive
                    Layout.preferredWidth: 320
                    Layout.fillWidth: false
                    Layout.fillHeight: true

                    PreviewPanel {
                        anchors.fill: parent
                    }

                }

            }

            FooterBar {
                objectName: "settingsFooter"
                visible: (root.currentPage !== "bluetooth" && root.currentPage !== "displays"
                          && root.currentPage !== "notifications") || root.saveCoordinator.isDirty
                         || root.saveCoordinator.isBusy || root.saveCoordinator.conflicts.length > 0
                saveCoordinator: root.saveCoordinator
                shellStatus: root.shellStatus
                appVersion: root.appVersion
                Layout.fillWidth: true
            }

        }

    }
}
