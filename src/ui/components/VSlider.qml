import QtQuick
import QtQuick.Controls
import "../theme"

/// Themed slider used by the inspector and dialogs. It keeps the same track
/// and handle language as the transport slider without repeating the styling
/// at every call site.
Slider {
    id: root

    implicitHeight: 24

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 3
        radius: 2
        color: Theme.surfaceActive

        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: parent.radius
            color: Theme.accent
        }
    }

    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: 12
        height: 12
        radius: 6
        color: Theme.textPrimary
        border.width: 2
        border.color: Theme.accent
    }
}
