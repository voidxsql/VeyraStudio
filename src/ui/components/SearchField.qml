import QtQuick
import QtQuick.Controls
import "../theme"

Item {
    id: root

    property alias text: field.text
    property string placeholder: I18n.t("Search")

    signal accepted()

    implicitHeight: Theme.controlHeight

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSm
        color: Theme.surfaceAlt
        border.width: 1
        border.color: field.activeFocus ? Theme.accent : Theme.border
        Behavior on border.color { ColorAnimation { duration: Theme.durFast } }
    }

    Icon {
        anchors.left: parent.left
        anchors.leftMargin: Theme.space2 + 2
        anchors.verticalCenter: parent.verticalCenter
        name: "search"
        size: 15
        iconOpacity: field.activeFocus ? 0.85 : 0.55
    }

    TextField {
        id: field
        anchors.left: parent.left
        anchors.leftMargin: Theme.space8 - 2
        anchors.right: clearButton.visible ? clearButton.left : parent.right
        anchors.rightMargin: clearButton.visible ? 0 : Theme.space2
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        padding: 0
        color: Theme.textPrimary
        placeholderText: root.placeholder
        placeholderTextColor: Theme.textMuted
        selectionColor: Theme.accent
        selectedTextColor: Theme.textOnAccent
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        verticalAlignment: TextInput.AlignVCenter
        background: Item {}
        selectByMouse: true
        onAccepted: root.accepted()
        Keys.onEscapePressed: {
            field.text = ""
            event.accepted = true
        }
    }

    VIconButton {
        id: clearButton
        anchors.right: parent.right
        anchors.rightMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        visible: field.text.length > 0
        compact: true
        iconName: "close"
        iconSize: 13
        tooltip: I18n.t("Clear search")
        onClicked: {
            field.text = ""
            field.forceActiveFocus()
        }
    }
}
