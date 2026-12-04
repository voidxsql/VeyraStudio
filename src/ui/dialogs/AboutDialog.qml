import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Dialog {
    id: root

    width: 460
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
            title: I18n.t("About Veyra Studio")
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space5

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4

                Rectangle {
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    radius: Theme.radiusLg
                    color: Theme.accentFaint
                    border.width: 1
                    border.color: Theme.accentBorder

                    AppLogo {
                        anchors.centerIn: parent
                        size: 44
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("Veyra Studio")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontHeading
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("Version ") + App.appVersion
                        color: Theme.accentHover
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontSmall
                        textFormat: Text.PlainText
                    }

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("A native video editor for Linux.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        textFormat: Text.PlainText
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: I18n.t("Veyra Studio is built with C++20, Qt 6, and FFmpeg. It is designed for Wayland on Fedora with a compact, non-destructive editing workflow.")
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                lineHeight: 1.4
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: infoColumn.implicitHeight + Theme.space4
                radius: Theme.radiusSm
                color: Theme.surfaceAlt
                border.width: 1
                border.color: Theme.border

                ColumnLayout {
                    id: infoColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.space3
                    spacing: 0

                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Qt runtime")
                        value: App.qtVersion
                        labelWidth: 110
                        mono: true
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("FFmpeg")
                        value: App.ffmpegVersion
                        labelWidth: 110
                        mono: true
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Project format")
                        value: "veyra-project · v" + App.projectFormatVersion
                        labelWidth: 110
                        mono: true
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("License")
                        value: "MIT"
                        labelWidth: 110
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: I18n.t("Inter and JetBrains Mono are bundled under the SIL Open Font License.")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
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
