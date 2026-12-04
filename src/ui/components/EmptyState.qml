import QtQuick
import QtQuick.Layouts
import "../theme"

Item {
    id: root

    property string icon: "sparkles"
    property string title: ""
    property string body: ""
    property string actionText: ""
    property string actionIcon: ""
    property bool compact: false

    signal actionClicked()

    Column {
        id: column
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.space8, root.compact ? 250 : 310)
        spacing: Theme.space3

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.compact ? 48 : 62
            height: width
            radius: Theme.radiusXl
            color: Theme.accentFaint
            border.width: 1
            border.color: Theme.accentBorder

            Icon {
                anchors.centerIn: parent
                name: root.icon
                size: root.compact ? 21 : 27
                iconOpacity: 0.92
            }
        }

        Text {
            width: parent.width
            text: root.title
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: root.compact ? Theme.fontSubtitle : Theme.fontTitle
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }

        Text {
            width: parent.width
            text: root.body
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            lineHeight: 1.35
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: text.length > 0
            textFormat: Text.PlainText
        }

        Item {
            width: 1
            height: Theme.space1
        }

        VButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.actionText.length > 0
            text: root.actionText
            iconName: root.actionIcon
            variant: "secondary"
            compact: root.compact
            onClicked: root.actionClicked()
        }
    }
}
