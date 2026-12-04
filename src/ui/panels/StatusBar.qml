import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Rectangle {
    id: root

    readonly property color kindColor: {
        switch (App.statusKind) {
        case "success": return Theme.success
        case "warning": return Theme.warning
        case "error": return Theme.danger
        default: return Theme.info
        }
    }

    implicitHeight: Theme.statusBarHeight
    color: Theme.bg
    border.width: 0

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.divider
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.space4
        anchors.rightMargin: Theme.space4
        spacing: Theme.space2

        Rectangle {
            Layout.preferredWidth: 5
            Layout.preferredHeight: 5
            radius: 3
            color: root.kindColor
            Layout.alignment: Qt.AlignVCenter
        }

        Text {
            text: App.statusMessage
            color: Theme.textSecondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontMicro
            elide: Text.ElideRight
            Layout.maximumWidth: 330
            Layout.alignment: Qt.AlignVCenter
            textFormat: Text.PlainText
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 12
            color: Theme.divider
            Layout.alignment: Qt.AlignVCenter
        }

        Text {
            id: pathText
            Layout.fillWidth: true
            text: App.filePath.length > 0 ? App.filePath : "Not saved yet"
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontMicro
            elide: Text.ElideMiddle
            Layout.alignment: Qt.AlignVCenter
            textFormat: Text.PlainText

            HoverHandler {
                id: pathHover
            }

            ToolTip.visible: pathHover.hovered && App.filePath.length > 0
            ToolTip.text: App.filePath
            ToolTip.delay: 700
        }

        Text {
            visible: App.activeProbes > 0
            text: App.activeProbes === 1 ? "Reading media…" : "Reading " + App.activeProbes + " media…"
            color: Theme.accentHover
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontMicro
            Layout.alignment: Qt.AlignVCenter
            textFormat: Text.PlainText
        }

        Text {
            text: App.mediaCount + (App.mediaCount === 1 ? " media item" : " media items")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontMicro
            Layout.alignment: Qt.AlignVCenter
            textFormat: Text.PlainText
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 12
            color: Theme.divider
            Layout.alignment: Qt.AlignVCenter
        }

        Text {
            text: I18n.t("Veyra Studio ") + App.appVersion
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontMicro
            Layout.alignment: Qt.AlignVCenter
            textFormat: Text.PlainText
        }
    }
}
