import QtQuick
import "../theme"

Rectangle {
    id: root

    property string text: ""
    property string tone: "neutral"

    readonly property color foreground: {
        switch (tone) {
        case "accent": return Theme.accentHover
        case "danger": return Theme.danger
        case "success": return Theme.success
        case "warning": return Theme.warning
        default: return Theme.textSecondary
        }
    }
    readonly property color fill: {
        switch (tone) {
        case "accent": return Theme.accentFaint
        case "danger": return Theme.dangerSoft
        case "success": return Theme.successSoft
        case "warning": return Theme.warningSoft
        default: return Theme.surfaceAlt
        }
    }

    implicitWidth: label.implicitWidth + Theme.space2 * 2
    implicitHeight: 20
    radius: Theme.radiusPill
    color: fill
    border.width: 1
    border.color: tone === "neutral" ? Theme.border : Qt.alpha(foreground, 0.28)

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontMicro
        font.weight: Font.DemiBold
        font.letterSpacing: 0.2
        textFormat: Text.PlainText
    }
}
