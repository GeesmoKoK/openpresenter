import QtQuick

// The rows of a menu that come from a list and have fixed items after them. With a Repeater, rows made after the menu itself
// (the list changed) go to its end, under those items. `before`: the first fixed item that follows.
Instantiator {
    required property var menu
    required property var before
    onObjectAdded: (i, row) => {
        let at = 0
        while (at < menu.count && menu.itemAt(at) !== before) ++at
        menu.insertItem(at, row)
    }
    onObjectRemoved: (i, row) => menu.removeItem(row)
}
