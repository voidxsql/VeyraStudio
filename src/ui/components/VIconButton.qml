import QtQuick
import QtQuick.Controls
import "../theme"

AbstractButton {
    id: root

    property string iconName: ""
    property string tooltip: ""
    property int iconSize: 17
    property bool compact: false
    property bool danger: false
    /// Tint for the icon. Defaults to the theme's neutral icon colour; callers
    /// on fixed backgrounds (for example the full-screen preview) override it.
    property color iconColor: Theme.iconColor

    implicitWidth: compact ? 28 : 32
    implicitHeight: implicitWidth
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1.0 : 0.4
    Accessible.name: tooltip

    contentItem: Icon {
        name: root.iconName
        size: root.iconSize
        color: root.iconColor
        iconOpacity: root.danger ? 0.95 : (root.hovered ? 1.0 : 0.78)
        anchors.centerIn: parent
    }

    background: Rectangle {
        radius: Theme.radiusSm
        color: root.pressed ? Theme.surfaceActive
                            : root.hovered ? Theme.surfaceHover
                            : "transparent"
        border.width: root.activeFocus ? 1 : 0
        border.color: Theme.accent
        Behavior on color { ColorAnimation { duration: Theme.durFast } }
    }

    ToolTip.visible: hovered && tooltip.length > 0
    ToolTip.text: tooltip
    ToolTip.delay: 550
}
