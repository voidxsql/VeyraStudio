import QtQuick
import "../theme"

/// Inline validation feedback for dialogs. The caller supplies the width via
/// Layout.fillWidth and the component collapses when there is no message.
Rectangle {
    id: root

    property string message: ""

    visible: message.length > 0
    implicitHeight: visible ? messageText.implicitHeight + Theme.space3 : 0
    radius: Theme.radiusSm
    color: Theme.dangerSoft
    border.width: 1
    border.color: Theme.dangerBorder

    Text {
        id: messageText
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: Theme.space3
        anchors.rightMargin: Theme.space3
        text: root.message
        color: Theme.danger
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        visible: root.visible
    }
}
