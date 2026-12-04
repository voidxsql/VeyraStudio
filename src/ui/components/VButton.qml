import QtQuick
import QtQuick.Controls
import "../theme"

AbstractButton {
    id: root

    property string iconName: ""
    property string variant: "secondary"
    property bool compact: false
    property string tooltip: ""
    property int iconSize: 16

    readonly property color fgColor: {
        if (!enabled)
            return Theme.textDisabled
        switch (variant) {
        case "primary": return Theme.textOnAccent
        case "danger": return Theme.danger
        case "ghost": return Theme.textSecondary
        default: return Theme.textPrimary
        }
    }
    readonly property color baseColor: {
        switch (variant) {
        case "primary": return Theme.accent
        case "danger": return Theme.dangerSoft
        case "ghost": return "transparent"
        default: return Theme.surfaceAlt
        }
    }
    readonly property color hoverColor: {
        switch (variant) {
        case "primary": return Theme.accentHover
        case "danger": return Qt.alpha(Theme.danger, 0.16)
        case "ghost": return Theme.surfaceHover
        default: return Theme.surfaceHover
        }
    }
    readonly property color pressColor: {
        switch (variant) {
        case "primary": return Theme.accentPressed
        case "danger": return Qt.alpha(Theme.danger, 0.24)
        default: return Theme.surfaceActive
        }
    }
    readonly property color outlineColor: {
        if (activeFocus)
            return Theme.accent
        switch (variant) {
        case "primary": return Theme.accent
        case "danger": return Theme.dangerBorder
        case "ghost": return "transparent"
        default: return Theme.border
        }
    }
    readonly property bool outlined: variant !== "ghost"

    implicitHeight: compact ? Theme.controlHeightSmall : Theme.controlHeight
    implicitWidth: contentRow.implicitWidth + leftPadding + rightPadding
    leftPadding: compact ? Theme.space2 + 2 : Theme.space3
    rightPadding: compact ? Theme.space2 + 2 : Theme.space3
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1.0 : 0.42
    Accessible.name: root.text.length > 0 ? root.text : root.tooltip

    contentItem: Row {
        id: contentRow
        spacing: Theme.space1 + 1

        Icon {
            visible: root.iconName.length > 0
            name: root.iconName
            size: root.iconSize
            color: root.fgColor
            iconOpacity: root.enabled ? (root.variant === "primary" ? 0.95 : 0.85) : 0.6
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            visible: root.text.length > 0
            text: root.text
            color: root.fgColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.weight: Font.Medium
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    background: Rectangle {
        radius: Theme.radiusSm
        color: !root.enabled ? Theme.surfaceAlt
                             : root.pressed ? root.pressColor
                             : root.hovered ? root.hoverColor
                             : root.baseColor
        border.width: root.outlined ? 1 : 0
        border.color: root.outlineColor
        Behavior on color { ColorAnimation { duration: Theme.durFast } }
    }

    ToolTip.visible: hovered && tooltip.length > 0
    ToolTip.text: tooltip
    ToolTip.delay: 550
}
