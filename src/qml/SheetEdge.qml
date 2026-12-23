import QtQuick
import OpenPresenter

// Last child of a sheet (or beside it, given `of`): takes the point off its corners, whatever is under them.
Rectangle {
    property Item of: parent
    x: (of === parent ? 0 : of.x) - 3; y: (of === parent ? 0 : of.y) - 3
    width: of.width + 6; height: of.height + 6
    z: 1000; radius: 6; color: "transparent"
    border.width: 3; border.color: Theme.window
}
