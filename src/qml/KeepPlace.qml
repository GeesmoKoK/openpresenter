import QtQuick

// The model of a view, given as an array: a new array builds the rows again and the view would go back to its top.
// `key`: what the list shows; another one (another playlist) does start at the top.
QtObject {
    id: keep
    required property Flickable view
    property var items
    property var key
    property var lastKey
    onItemsChanged: show(items)
    function show(items) {
        const y = key === lastKey ? view.contentY - view.originY : -view.topMargin
        lastKey = key
        view.model = items
        view.forceLayout()
        view.contentY = view.originY + Math.max(-view.topMargin, Math.min(y, view.contentHeight + view.bottomMargin - view.height))
    }
}
