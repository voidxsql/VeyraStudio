import QtQuick
import QtQuick.Controls
import "../theme"

Switch {
    id: root

    implicitWidth: 38
    implicitHeight: 22
    spacing: 0
    focusPolicy: Qt.StrongFocus
    Accessible.name: text

    indicator: Rectangle {
        implicitWidth: 38
        implicitHeight: 22
        x: 0
        y: (root.height - height) / 2
        radius: height / 2
        color: root.checked ? Theme.accent : Theme.surfaceActive
        border.width: 1
        border.color: root.activeFocus ? Theme.accentHover
                                       : root.checked ? Theme.accent : Theme.border
        Behavior on color { ColorAnimation { duration: Theme.durNormal } }

        Rectangle {
            x: root.checked ? parent.width - width - 3 : 3
            y: 3
            width: 16
            height: 16
            radius: width / 2
            color: root.checked ? Theme.textOnAccent : Theme.textMuted
            Behavior on x { NumberAnimation { duration: Theme.durNormal; easing: Theme.easingStandard } }
            Behavior on color { ColorAnimation { duration: Theme.durNormal } }
        }
    }

    contentItem: Item {}
}
