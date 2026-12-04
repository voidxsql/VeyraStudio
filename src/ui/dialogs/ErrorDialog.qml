import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"
import "../theme"

Dialog {
    id: root

    property string heading: "Something went wrong"
    property string message: ""
    property string details: ""

    function show(headingText, messageText, detailsText) {
        heading = headingText && headingText.length > 0 ? headingText : "Something went wrong"
        message = messageText || ""
        details = detailsText || ""
        open()
    }

    width: 520
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay

    background: Rectangle {
        color: Theme.surfaceRaised
        radius: Theme.radiusLg
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        spacing: 0

        DialogHeader {
            Layout.fillWidth: true
            title: root.heading
            subtitle: I18n.t("Veyra Studio could not complete this action.")
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space4

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                Rectangle {
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: Theme.radiusSm
                    color: Theme.dangerSoft
                    border.width: 1
                    border.color: Theme.dangerBorder

                    Icon {
                        anchors.centerIn: parent
                        name: "alert"
                        size: 18
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: root.message.length > 0 ? root.message : "An unexpected error occurred."
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    lineHeight: 1.35
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: root.details.length > 0
                implicitHeight: detailsFlick.implicitHeight + Theme.space3
                radius: Theme.radiusSm
                color: Theme.bgDeep
                border.width: 1
                border.color: Theme.border

                Flickable {
                    id: detailsFlick
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.space2
                    implicitHeight: Math.min(132, detailsText.contentHeight + 4)
                    contentWidth: width
                    contentHeight: detailsText.contentHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: VScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    TextEdit {
                        id: detailsText
                        width: detailsFlick.width
                        text: root.details
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                        color: Theme.textMuted
                        selectionColor: Theme.accent
                        selectedTextColor: Theme.textOnAccent
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            color: "transparent"

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.divider
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space6
                anchors.rightMargin: Theme.space6
                spacing: Theme.space2

                Item {
                    Layout.fillWidth: true
                }

                VButton {
                    text: I18n.t("Close")
                    variant: "primary"
                    onClicked: root.close()
                }
            }
        }
    }
}
