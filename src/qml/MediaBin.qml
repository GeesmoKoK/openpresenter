import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.folderlistmodel
import Ambon

// Media Bin (SPEC §1.8): outline (media folders) + grid of media cues + footer.
Rectangle {
    id: root
    color: Theme.window
    property real thumb: 150
    property string folder: "file://" + App.proRoot + "/Media"
    property string filter: ""

    FolderListModel {
        id: files
        folder: root.folder
        nameFilters: ["*.jpg", "*.jpeg", "*.png", "*.gif", "*.bmp", "*.webp", "*.tif", "*.tiff", "*.heic",
                      "*.mp4", "*.mov", "*.m4v", "*.avi", "*.mkv", "*.webm", "*.mpg", "*.wmv"]
        showDirs: false
        caseSensitive: false
    }
    FolderListModel {
        id: dirs
        folder: "file://" + App.proRoot + "/Media"
        showFiles: false
    }

    SplitView {
        anchors.fill: parent
        handle: Rectangle { implicitWidth: 1; color: Theme.separator }
        Rectangle {
            SplitView.preferredWidth: 180
            color: Theme.panel
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.toolbar
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Media"); color: Theme.text; font.pixelSize: Theme.body; font.weight: Font.DemiBold }
                }
                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    model: [{ name: qsTr("Video Inputs"), url: "", iconName: "livevideo" }, { name: qsTr("Media"), url: "file://" + App.proRoot + "/Media", iconName: "folder" }]
                        .concat(Array.from({ length: dirs.count }, (_, i) => ({ name: dirs.get(i, "fileName"), url: dirs.get(i, "fileUrl").toString(), iconName: "playlist" })))
                    delegate: Rectangle {
                        width: ListView.view.width; height: Theme.rowHeight
                        color: root.folder === modelData.url ? Theme.select : "transparent"
                        Icon { id: fi; name: modelData.iconName; size: 14; x: 10; anchors.verticalCenter: parent.verticalCenter; color: Theme.textDim }
                        Text { anchors.left: fi.right; anchors.leftMargin: 6; anchors.verticalCenter: parent.verticalCenter; text: modelData.name; color: Theme.text; font.pixelSize: Theme.body }
                        MouseArea { anchors.fill: parent; onClicked: if (modelData.url) root.folder = modelData.url }
                    }
                }
            }
        }
        ColumnLayout {
            spacing: 0
            GridView {
                id: grid
                objectName: "mediaGrid"
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                leftMargin: 8; topMargin: 8
                cellWidth: root.thumb + 8
                cellHeight: root.thumb * 9 / 16 + 26
                model: files
                ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    width: grid.cellWidth; height: grid.cellHeight
                    visible: !root.filter || fileName.toLowerCase().indexOf(root.filter.toLowerCase()) >= 0
                    readonly property bool isVideo: App.isVideoFile(fileUrl.toString())
                    readonly property bool live: App.mediaSource === fileUrl.toString()
                    Rectangle {
                        id: th
                        width: root.thumb; height: root.thumb * 9 / 16
                        color: "black"
                        border.width: live ? 3 : 0
                        border.color: Theme.live
                        Image {
                            anchors.fill: parent; anchors.margins: th.border.width
                            source: isVideo ? "" : fileUrl
                            sourceSize.width: 320
                            asynchronous: true
                            fillMode: Image.PreserveAspectFit
                        }
                        Icon { visible: isVideo; anchors.centerIn: parent; name: "video"; size: 28; color: Theme.textDim }
                    }
                    Text { anchors.top: th.bottom; anchors.topMargin: 3; width: root.thumb; text: fileBaseName; color: Theme.text; font.pixelSize: Theme.small; elide: Text.ElideMiddle; horizontalAlignment: Text.AlignHCenter }
                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onClicked: (e) => { if (e.button === Qt.RightButton) { scalingMenu.file = fileUrl.toString(); scalingMenu.popup() } else App.triggerMedia(fileUrl.toString(), isVideo) } }
                }
                Text { anchors.centerIn: parent; visible: files.count === 0; text: qsTr("Drag images and videos here\n(%1)").arg(App.proRoot + "/Media"); color: Theme.textDisabled; horizontalAlignment: Text.AlignHCenter; font.pixelSize: Theme.body }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 8
                    ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 28; implicitHeight: 24 }
                    TransitionButton { objectName: "mediaTransition"; which: "media" }
                    Text { text: qsTr("Dissolve  1.0s"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Item { Layout.fillWidth: true }
                    TextField { implicitWidth: 140; implicitHeight: 22; placeholderText: qsTr("Filter"); font.pixelSize: Theme.small; color: Theme.text; background: Rectangle { radius: 4; color: Theme.control }
                        onTextChanged: root.filter = text }
                    Slider { implicitWidth: 100; from: 90; to: 300; value: root.thumb; onMoved: root.thumb = value }
                }
            }
        }
    }

    Menu {   // Scaling (SPEC §1.8)
        id: scalingMenu
        property string file
        title: qsTr("Scaling")
        Repeater {
            model: [["fit", qsTr("Scale to Fit")], ["fill", qsTr("Scale to Fill")], ["stretch", qsTr("Stretch to Fill")], ["blur", qsTr("Scale + Blur")]]
            MenuItem { text: modelData[1]; checkable: true; checked: { if (Screens.revision < 0) return undefined; return Screens.mediaScaling(scalingMenu.file) === modelData[0] } onTriggered: Screens.setMediaScaling(scalingMenu.file, modelData[0]) }
        }
    }
}
