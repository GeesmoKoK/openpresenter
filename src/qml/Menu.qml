import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Compact dark menu; shadows QtQuick.Controls' Menu in every file that imports OpenPresenter last.
// The delegate (used for Actions and submenu rows) is our compact MenuItem.
C.Menu {
    id: menu
    topPadding: 4; bottomPadding: 4
    // as wide as the widest row, like a native menu
    readonly property real widest: { let w = 0; for (let i = 0; i < count; ++i) { const it = itemAt(i); if (it) w = Math.max(w, it.implicitWidth) } return w }
    implicitWidth: Math.max(180, widest + leftPadding + rightPadding)
    delegate: MenuItem {}
    // every row exists: with separators among them a long list guesses its length and jumps back
    Component.onCompleted: { contentItem.cacheBuffer = 100000; contentItem.boundsBehavior = Flickable.StopAtBounds }
    background: Rectangle {
        implicitWidth: 180
        color: Theme.panelAlt
        border.color: Theme.controlHover
    }
}
