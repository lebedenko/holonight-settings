import Holonight.Controls
import Holonight.Core
import HolonightSettings
import QtQuick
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

    ProfileModel {
        id: profile
        onChanged: {
            if (!profile.available && root.currentPage === "profile")
                root.currentPage = "appearance";
        }
    }

    visible: true
    minimumWidth: 1244
    minimumHeight: 480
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
                    currentPage: root.currentPage
                    currentPageTitle: navPanel.currentPageTitle
                }

                HnSurfaceFrame {
                    id: previewFrame
                    objectName: "settingsPreviewFrame"
                    visible: root.currentPage !== "bluetooth"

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
                visible: root.currentPage !== "bluetooth" || root.saveCoordinator.isDirty
                         || root.saveCoordinator.isBusy || root.saveCoordinator.conflicts.length > 0
                saveCoordinator: root.saveCoordinator
                shellStatus: root.shellStatus
                appVersion: root.appVersion
                Layout.fillWidth: true
            }

        }

    }
}
