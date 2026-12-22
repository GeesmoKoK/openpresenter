import QtQuick
import QtQuick.Controls
import OpenPresenter

// Warning on a slide whose picture, video or audio file is not there (SlidesModel "missing").
Rectangle {
    property var missing: []
    objectName: "missingBadge"
    visible: missing.length > 0
    width: 20; height: 18; radius: 3
    color: "#CC000000"
    Icon { anchors.centerIn: parent; name: "warning"; size: 14; color: Theme.warn }
    HoverHandler { id: over }
    ToolTip.visible: over.hovered
    ToolTip.text: qsTr("File not found: %1").arg(Theme.plain(missing.map(m => m.name).join(", ")))
}
