import QtQuick
import QtQuick.Layouts
import "../theme"

Item {
    id: root

    property string title: ""
    property string subtitle: ""
    property bool closable: true
    property bool showDivider: true

    signal closeRequested()

    implicitHeight: 76

    Column {
        anchors.left: parent.left
        anchors.right: closeButton.left
        anchors.leftMargin: Theme.space6
        anchors.rightMargin: Theme.space3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4

        Text {
            width: parent.width
            text: root.title
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }

        Text {
            width: parent.width
            text: root.subtitle
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.WordWrap
            visible: text.length > 0
            textFormat: Text.PlainText
        }
    }

    VIconButton {
        id: closeButton
        anchors.right: parent.right
        anchors.rightMargin: Theme.space4
        anchors.verticalCenter: parent.verticalCenter
        visible: root.closable
        compact: true
        iconName: "close"
        iconSize: 14
        tooltip: I18n.t("Close")
        onClicked: root.closeRequested()
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.divider
        visible: root.showDivider
    }
}
