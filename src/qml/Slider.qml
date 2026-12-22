import QtQuick
import QtQuick.Templates as T
import OpenPresenter

// Slim dark slider; shadows QtQuick.Controls' Slider in every file that imports OpenPresenter last.
T.Slider {
    id: s
    implicitWidth: horizontal ? 120 : 18
    implicitHeight: horizontal ? 18 : 120
    padding: 2
    background: Rectangle {
        x: s.horizontal ? s.leftPadding : (s.width - width) / 2
        y: s.horizontal ? (s.height - height) / 2 : s.topPadding
        width: s.horizontal ? s.availableWidth : 3
        height: s.horizontal ? 3 : s.availableHeight
        radius: 1.5
        color: Theme.controlPressed
        Rectangle {
            y: s.horizontal ? 0 : s.visualPosition * parent.height
            width: s.horizontal ? s.visualPosition * parent.width : parent.width
            height: s.horizontal ? parent.height : (1 - s.visualPosition) * parent.height
            radius: 1.5
            color: s.enabled ? Theme.select : Theme.textDisabled
        }
    }
    handle: Rectangle {
        x: s.horizontal ? s.leftPadding + s.visualPosition * (s.availableWidth - width) : (s.width - width) / 2
        y: s.horizontal ? (s.height - height) / 2 : s.topPadding + s.visualPosition * (s.availableHeight - height)
        width: 12; height: 12; radius: 6
        color: s.enabled ? "#D8D8DC" : Theme.textDisabled
        border.color: s.visualFocus ? Theme.select : Theme.separator
        border.width: s.visualFocus ? 2 : 1
    }
}
