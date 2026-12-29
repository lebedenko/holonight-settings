pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import HolonightSettings

HnApplicationWindow {
    id: root
    required property WallpaperController controller
    required property WallpaperModel browser
    required property WallpaperFilter wallpapers
    readonly property var details: {
        // Re-evaluate details when the asynchronous wallpaper scan finishes.
        void browser.loading;
        return browser.details(controller.selectedPath);
    }
    visible: true
    title: qsTr("HoloNight Wallpaper")
    width: 1240
    height: 800
    minimumWidth: 960
    minimumHeight: 640
    onClosing: {
        folderChooser.cancel();
        controller.discard();
    }

    PortalFolderChooser {
        id: folderChooser
        objectName: "wallpaperFolderChooser"
        onFolderSelected: folder => root.browser.addFolder(folder)
    }
    component Divider: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: HoloniightPalette.borderPassive
    }
    component PickerIcon: HnIcon {
        required property string asset
        source: navigation.iconSource(asset)
        rendering: HnIcon.Semantic
        size: 20
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.margins: 20
            Layout.leftMargin: 28
            spacing: 20
            PickerIcon {
                asset: "landscape"
                size: 30
                Layout.alignment: Qt.AlignTop
            }
            ColumnLayout {
                HnLabel {
                    rawText: qsTr("Wallpaper")
                    role: HnTypographyRole.Heading
                }
                HnLabel {
                    rawText: qsTr("Choose a wallpaper for your desktop")
                    color: HoloniightPalette.textMuted
                }
            }
        }
        Divider {}
        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 0
            NavPanel {
                id: navigation
                objectName: "wallpaperNavigation"
                Layout.preferredWidth: Math.max(212, root.width * 0.17)
                Layout.fillHeight: true
                headerVisible: false
                sectionIndex: 3
                sectionTitle: qsTr("Folders")
                currentPage: root.wallpapers.collection
                function iconSource(name: string): url {
                    return "qrc:/HolonightSettings/wallpaper-navigation/" + name + ".svg";
                }

                function folderPage(folder: string): var {
                    const kind = root.browser.folderKind(folder);
                    const holonight = kind === WallpaperModel.HolonightLegacy;
                    const pictures = kind === WallpaperModel.Pictures;
                    return {
                        key: folder,
                        label: holonight ? qsTr("HoloNight (legacy)") : folder.split("/").pop(),
                        iconSource: navigation.iconSource(holonight ? "landscape" : pictures ? "pictures" : "folder")
                    };
                }

                pages: [
                    {
                        key: "",
                        label: qsTr("All Wallpapers"),
                        iconSource: navigation.iconSource("gallery")
                    },
                    {
                        key: "favorites",
                        label: qsTr("Favorites"),
                        iconSource: navigation.iconSource("heart")
                    },
                    {
                        key: root.browser.holonightCollection,
                        label: qsTr("HoloNight"),
                        iconSource: navigation.iconSource("landscape")
                    },
                    ...root.browser.folders.map(folder => navigation.folderPage(folder)),
                    {
                        key: "add-folder",
                        label: qsTr("Add Folder…"),
                        iconSource: navigation.iconSource("folder-add")
                    }
                ]
                onPageRequested: key => {
                    if (key === "add-folder")
                        folderChooser.open();
                    else
                        root.wallpapers.collection = key;
                }
            }
            Rectangle {
                Layout.fillHeight: true
                implicitWidth: 1
                color: HoloniightPalette.borderPassive
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 12
                Layout.topMargin: 12
                Layout.bottomMargin: 12
                HnLoadingState {
                    titleText: qsTr("Loading wallpapers")
                    running: root.browser.loading
                    visible: running
                    Layout.fillWidth: true
                }
                HnLabel {
                    rawText: folderChooser.error
                    visible: rawText !== ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                HnLabel {
                    rawText: root.browser.error
                    visible: rawText !== ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                GridView {
                    id: grid
                    objectName: "wallpaperGrid"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    readonly property int columns: Math.max(1, Math.floor(width / 175))
                    cellWidth: width / columns
                    cellHeight: (cellWidth - 16) * 5 / 7 + 16
                    clip: true
                    model: root.wallpapers
                    keyNavigationEnabled: true
                    activeFocusOnTab: true
                    Keys.onReturnPressed: (currentItem as HnThumbnailDelegate)?.activated()
                    delegate: HnThumbnailDelegate {
                        id: tile
                        required property string imagePath
                        required property string imageTitle
                        required property url thumbnail
                        required property int index
                        objectName: "wallpaperTile-" + index
                        width: grid.cellWidth
                        height: grid.cellHeight
                        padding: 8
                        topInset: 5
                        bottomInset: 5
                        leftInset: 5
                        rightInset: 5
                        keyboardCursor: GridView.isCurrentItem && grid.activeFocus
                        highlighted: root.controller.selectedPath === imagePath
                        tooltip: imageTitle
                        Accessible.name: imageTitle
                        onActivated: {
                            grid.currentIndex = index;
                            root.controller.select(imagePath);
                        }
                        thumbnailContent: Image {
                            objectName: "wallpaperCrop-" + tile.index
                            source: tile.thumbnail
                            sourceSize: Qt.size(320, 200)
                            fillMode: Image.PreserveAspectCrop
                            clip: true
                            // Clip the outer edge of the border to round the image on software renderers too.
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: -8
                                radius: 14
                                color: "transparent"
                                border.width: 8
                                border.color: HoloniightPalette.background
                            }
                            Rectangle {
                                objectName: "wallpaperCheck-" + tile.index
                                visible: tile.highlighted
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 10
                                width: 24
                                height: 24
                                radius: 12
                                color: HoloniightPalette.selectionIndicator
                                HnLabel {
                                    anchors.centerIn: parent
                                    rawText: "✓"
                                    color: HoloniightPalette.background
                                    Accessible.ignored: true
                                }
                            }
                            asynchronous: true
                            HnLabel {
                                anchors.centerIn: parent
                                visible: parent.status === Image.Error
                                rawText: qsTr("Image unavailable")
                            }
                        }
                    }
                    HnEmptyState {
                        objectName: "wallpaperEmpty"
                        anchors.centerIn: parent
                        visible: grid.count === 0 && !root.browser.loading
                        titleText: root.wallpapers.collection === "favorites" ? qsTr("No favorites yet") : root.wallpapers.collection === root.browser.holonightCollection ? qsTr("No HoloNight wallpapers found.") : qsTr("No wallpapers found. Add a folder to begin.")
                        width: parent.width
                    }
                }
            }
            ColumnLayout {
                Layout.preferredWidth: root.width / 3
                Layout.fillWidth: false
                Layout.maximumWidth: root.width / 3
                Layout.fillHeight: true
                Layout.margins: 20
                spacing: 16
                Flickable {
                    id: detailsView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentHeight: detailsColumn.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    Controls.ScrollBar.vertical: Controls.ScrollBar {}
                    ColumnLayout {
                        id: detailsColumn
                        width: detailsView.width
                        spacing: 16
                        HnPreviewFrame {
                            Layout.fillWidth: true
                            Layout.preferredHeight: detailsView.width * 0.8
                            background: Rectangle {
                                color: HoloniightPalette.surfaceRaised
                                radius: 6
                                border.color: HoloniightPalette.borderPassive
                            }
                            padding: 1
                            // Keep the image loaded during loading/error presentation.
                            Image {
                                id: wallpaperImage
                                objectName: "wallpaperPreviewImage"
                                anchors.fill: parent
                                anchors.margins: parent.padding
                                source: root.controller.selectedImage
                                sourceSize: Qt.size(1200, 960)
                                asynchronous: true
                                fillMode: Image.PreserveAspectFit
                                visible: status === Image.Ready
                            }
                            previewState: wallpaperImage.status === Image.Null ? HnPreviewFrame.Empty : wallpaperImage.status === Image.Loading ? HnPreviewFrame.Loading : wallpaperImage.status === Image.Error ? HnPreviewFrame.Error : HnPreviewFrame.Content
                            loadingContent: Item {
                                Controls.BusyIndicator {
                                    anchors.centerIn: parent
                                    running: true
                                    Accessible.name: qsTr("Loading preview")
                                }
                            }
                            errorContent: Item {
                                Accessible.name: qsTr("No preview available")
                                Accessible.description: qsTr("Image cannot be loaded")
                                HoverHandler {
                                    id: wallpaperFailureHover
                                }
                                Controls.ToolTip.visible: wallpaperFailureHover.hovered
                                Controls.ToolTip.text: qsTr("Image cannot be loaded")
                                ColumnLayout {
                                    anchors.centerIn: parent
                                    width: parent.width
                                    HnIcon {
                                        id: wallpaperFileIcon
                                        Layout.alignment: Qt.AlignHCenter
                                        size: 64
                                        name: "image-x-generic"
                                        visible: !hasError
                                    }
                                    HnIcon {
                                        Layout.alignment: Qt.AlignHCenter
                                        size: 64
                                        visible: wallpaperFileIcon.hasError
                                        source: "qrc:/qt/qml/Holonight/Controls/assets/generic-file.svg"
                                    }
                                    HnLabel {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.Wrap
                                        role: HnTypographyRole.Caption
                                        color: HoloniightPalette.textMuted
                                        rawText: qsTr("No preview available")
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                HnLabel {
                                    rawText: root.details.title || root.controller.selectedPath.split("/").pop()
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Controls.ToolTip.visible: titleHover.hovered && truncated
                                    Controls.ToolTip.text: rawText
                                    HoverHandler {
                                        id: titleHover
                                    }
                                }
                                HnLabel {
                                    rawText: root.details.dimensions ? qsTr("%1 · %2").arg(root.details.dimensions).arg(Qt.locale().formattedDataSize(root.details.bytes, 1)) : ""
                                    color: HoloniightPalette.textMuted
                                    Layout.fillWidth: true
                                }
                            }
                            Controls.Button {
                                objectName: "wallpaperFavorite"
                                Layout.preferredWidth: implicitHeight
                                text: root.details.favorite ? qsTr("Remove from Favorites") : qsTr("Add to Favorites")
                                display: Controls.AbstractButton.IconOnly
                                icon.source: navigation.iconSource(root.details.favorite ? "heart-filled" : "heart")
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: text
                                enabled: root.controller.selectedPath !== ""
                                onClicked: root.browser.toggleFavorite(root.controller.selectedPath)
                            }
                        }
                        Divider {}
                        RowLayout {
                            spacing: 12
                            PickerIcon {
                                asset: "display"
                            }
                            HnLabel {
                                rawText: qsTr("Display")
                                Layout.preferredWidth: detailsView.width / 3
                            }
                            Controls.ComboBox {
                                objectName: "wallpaperDisplay"
                                model: root.controller.displays.map((name, index) => name || qsTr("Display %1").arg(index + 1))
                                Accessible.name: qsTr("Target display")
                                currentIndex: root.controller.target
                                Layout.fillWidth: true
                                onActivated: root.controller.target = currentIndex
                            }
                        }
                        RowLayout {
                            spacing: 12
                            PickerIcon {
                                asset: "displays"
                            }
                            HnLabel {
                                rawText: qsTr("Apply to all displays")
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                            }
                            Controls.Switch {
                                objectName: "wallpaperAllDisplays"
                                Accessible.name: qsTr("Apply to all displays")
                                checked: root.controller.allDisplays
                                onToggled: root.controller.allDisplays = checked
                            }
                        }
                        HnLabel {
                            objectName: "wallpaperError"
                            rawText: root.controller.error
                            visible: rawText !== ""
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        HnLabel {
                            rawText: qsTr("Wallpaper configuration changed externally.")
                            visible: root.controller.conflict
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            visible: root.controller.conflict
                            Controls.Button {
                                text: qsTr("Reload")
                                onClicked: root.controller.resolve(false)
                            }
                            Controls.Button {
                                text: qsTr("Keep pending")
                                onClicked: root.controller.resolve(true)
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: 16
                    Controls.Button {
                        objectName: "wallpaperClose"
                        text: qsTr("Close")
                        Layout.minimumWidth: 104
                        onClicked: root.close()
                    }
                    Controls.Button {
                        objectName: "wallpaperApply"
                        text: qsTr("Apply")
                        highlighted: true
                        enabled: root.controller.canApply
                        Layout.minimumWidth: 104
                        onClicked: root.controller.apply()
                    }
                }
            }
        }
    }
}
