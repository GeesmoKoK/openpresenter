import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Thin separator for the compact menus; shadows QtQuick.Controls' MenuSeparator.
C.MenuSeparator {
    topPadding: 4; bottomPadding: 4; leftPadding: 10; rightPadding: 10
    contentItem: Rectangle { implicitWidth: 160; implicitHeight: 1; color: Theme.highlight }
}
