import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Dialog {
    id: root

    signal saveRequested()
    signal discardRequested()
    signal cancelRequested()

    width: 500
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    anchors.centerIn: Overlay.overlay

    onOpened: saveButton.forceActiveFocus()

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
            title: I18n.t("Save changes?")
            subtitle: I18n.t("This project has edits that have not been saved.")
            closable: false
            onCloseRequested: root.cancelRequested()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space4

            Text {
                Layout.fillWidth: true
                text: {
                    const name = App.project ? App.project.name : "This project"
                    return "“" + name + "” contains unsaved changes. Save them before continuing?"
                }
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                lineHeight: 1.35
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }

            Text {
                Layout.fillWidth: true
                text: I18n.t("If you continue without saving, your changes since the last save will be lost.")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                lineHeight: 1.35
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 68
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

                VButton {
                    text: I18n.t("Cancel")
                    variant: "ghost"
                    onClicked: root.cancelRequested()
                }

                Item {
                    Layout.fillWidth: true
                }

                VButton {
                    text: I18n.t("Don't save")
                    variant: "danger"
                    onClicked: root.discardRequested()
                }

                VButton {
                    id: saveButton
                    text: I18n.t("Save")
                    iconName: "save"
                    variant: "primary"
                    onClicked: root.saveRequested()
                }
            }
        }
    }
}
