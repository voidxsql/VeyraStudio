import QtQuick
import QtQuick.Controls
import "../theme"

Item {
    id: root

    property string label: ""
    property string value: ""
    property bool wrap: false
    property bool mono: false
    property color valueColor: Theme.textPrimary
    property int labelWidth: 92

    implicitHeight: Math.max(labelText.implicitHeight, valueText.implicitHeight) + Theme.space2

    Text {
        id: labelText
        anchors.left: parent.left
        anchors.top: parent.top
        width: root.labelWidth
        text: root.label
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    Text {
        id: valueText
        anchors.left: labelText.right
        anchors.right: parent.right
        anchors.top: parent.top
        text: root.value.length > 0 ? root.value : "—"
        color: root.valueColor
        font.family: root.mono ? Theme.monoFamily : Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        wrapMode: root.wrap ? Text.WrapAtWordBoundaryOrAnywhere : Text.NoWrap
        elide: root.wrap ? Text.ElideNone : Text.ElideMiddle
        textFormat: Text.PlainText
        maximumLineCount: root.wrap ? 3 : 1
    }

    HoverHandler {
        id: hover
    }

    ToolTip.visible: hover.hovered && valueText.truncated
    ToolTip.text: root.value
    ToolTip.delay: 650
}
