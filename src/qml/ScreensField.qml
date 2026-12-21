import QtQuick
import QtQuick.Layouts

// Inspector row: secondary label on the left, editor(s) on the right.
RowLayout {
    property alias label: lbl.text
    default property alias editors: box.data
    spacing: 8
    Layout.fillWidth: true
    Text { id: lbl; Layout.preferredWidth: 110; color: Theme.textDim; font.pixelSize: Theme.small; elide: Text.ElideRight }
    RowLayout { id: box; Layout.fillWidth: true; spacing: 4 }
}
