import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"

MenuItem {
    id: root

    property string iconName: ""
    property bool destructive: false
    property string shortcutText: ""

    implicitHeight: 32
    leftPadding: Theme.space2
    rightPadding: Theme.space2
    opacity: enabled ? 1.0 : 0.38
    Accessible.name: text

    contentItem: RowLayout {
        spacing: Theme.space2

        Icon {
            visible: root.iconName.length > 0
            name: root.iconName
            size: 15
            iconOpacity: root.destructive ? 0.9 : 0.7
            Layout.alignment: Qt.AlignVCenter
        }

        Text {
            Layout.fillWidth: true
            text: root.text
            color: root.destructive ? Theme.danger : Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            font.weight: Font.Normal
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
        }

        Text {
            visible: text.length > 0
            text: root.shortcutText
            color: Theme.textMuted
            font.family: Theme.monoFamily
            font.pixelSize: Theme.fontMicro
            Layout.alignment: Qt.AlignVCenter
        }
    }

    arrow: Item {
        implicitWidth: 14
        implicitHeight: 14
        Icon {
            anchors.centerIn: parent
            name: "chevron-right"
            size: 12
            iconOpacity: 0.55
            visible: !!root.subMenu
        }
    }

    indicator: Item {
        implicitWidth: 0
        implicitHeight: 0
    }

    background: Rectangle {
        radius: Theme.radiusSm
        color: root.highlighted ? Theme.surfaceHover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.durFast } }
    }
}
