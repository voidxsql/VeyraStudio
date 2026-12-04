import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root

    property string message: ""
    property string kind: "info"
    property bool showing: false

    readonly property color tone: {
        switch (kind) {
        case "success": return Theme.success
        case "warning": return Theme.warning
        case "error": return Theme.danger
        default: return Theme.info
        }
    }
    readonly property string iconName: {
        switch (kind) {
        case "success": return "check"
        case "warning": return "warning"
        case "error": return "alert"
        default: return "info"
        }
    }

    function show(text, type) {
        message = text
        kind = type || "info"
        showing = true
        hideTimer.restart()
    }

    width: Math.min(contentRow.implicitWidth + Theme.space6, 620)
    height: 42
    radius: Theme.radiusMd
    color: Theme.surfaceRaised
    border.width: 1
    border.color: Qt.alpha(tone, 0.38)
    opacity: showing ? 1.0 : 0.0
    visible: opacity > 0
    z: 100
    Accessible.name: message

    transform: Translate {
        y: root.showing ? 0 : 8
        Behavior on y { NumberAnimation { duration: Theme.durNormal; easing: Theme.easingStandard } }
    }

    Behavior on opacity {
        NumberAnimation { duration: Theme.durNormal; easing: Theme.easingStandard }
    }

    RowLayout {
        id: contentRow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: Theme.space4
        anchors.rightMargin: Theme.space4
        spacing: Theme.space2

        Icon {
            name: root.iconName
            size: 15
            Layout.alignment: Qt.AlignVCenter
        }

        Text {
            Layout.fillWidth: true
            text: root.message
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
            maximumLineCount: 1
            textFormat: Text.PlainText
        }

        Rectangle {
            Layout.preferredWidth: 5
            Layout.preferredHeight: 5
            radius: 3
            color: root.tone
            Layout.alignment: Qt.AlignVCenter
        }
    }

    Timer {
        id: hideTimer
        interval: 4200
        onTriggered: root.showing = false
    }
}
