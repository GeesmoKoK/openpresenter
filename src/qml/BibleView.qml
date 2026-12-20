import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Bible mode (SPEC §3.4). Translation/reference search and slide generation are filled in by the Bible module.
Rectangle {
    color: Theme.window
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 12
        RowLayout {
            ComboBox { implicitWidth: 160; model: [qsTr("No Bibles installed")] }
            TextField { Layout.fillWidth: true; placeholderText: qsTr("Reference (e.g. John 3:16-18)"); color: Theme.text; background: Rectangle { color: Theme.control; radius: 4 } }
        }
        Item { Layout.fillHeight: true; Layout.fillWidth: true }
    }
}
