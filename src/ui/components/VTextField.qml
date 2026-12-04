import QtQuick
import QtQuick.Controls
import "../theme"

TextField {
    id: root

    implicitHeight: Theme.controlHeight
    leftPadding: Theme.space3
    rightPadding: Theme.space3
    color: Theme.textPrimary
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.accent
    selectedTextColor: Theme.textOnAccent
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    clip: true

    background: Rectangle {
        radius: Theme.radiusSm
        color: root.enabled ? Theme.surfaceAlt : Theme.surface
        border.width: 1
        border.color: root.activeFocus ? Theme.accent
                                       : root.hovered ? Theme.borderStrong
                                                      : Theme.border
        Behavior on border.color { ColorAnimation { duration: Theme.durFast } }
    }
}
