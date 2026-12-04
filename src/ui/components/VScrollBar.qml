import QtQuick
import QtQuick.Controls
import "../theme"

ScrollBar {
    id: root

    minimumSize: 0.08
    implicitWidth: 8
    implicitHeight: 8
    padding: 2

    background: Item {}

    contentItem: Rectangle {
        implicitWidth: 4
        implicitHeight: 4
        radius: 2
        color: Theme.borderStrong
        opacity: root.pressed ? 1.0 : root.hovered ? 0.85 : 0.45
        Behavior on opacity { NumberAnimation { duration: Theme.durFast } }
    }
}
