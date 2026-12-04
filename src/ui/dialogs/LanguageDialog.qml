import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

/// First-run language chooser. Portuguese (Brazil) is the default so the very
/// first launch already feels local; English stays one click away and the
/// choice can be changed later in Preferences.
Dialog {
    id: root

    property string selectedLanguage: "pt_BR"

    signal chosen()

    width: 560
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    anchors.centerIn: Overlay.overlay

    function openForFirstRun() {
        selectedLanguage = App.settings.language
        open()
    }

    function confirm() {
        App.settings.language = selectedLanguage
        App.settings.languageChosen = true
        chosen()
        close()
    }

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
            title: I18n.t("Choose your language")
            subtitle: I18n.t("You can change this later in Preferences.")
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space3

            Repeater {
                model: [
                    { "key": "pt_BR", "title": "Português (Brasil)", "note": "Padrão · Português brasileiro" },
                    { "key": "en", "title": "English", "note": "English (secondary)" }
                ]

                Rectangle {
                    id: languageCard
                    required property var modelData

                    readonly property bool active: root.selectedLanguage === modelData.key

                    Layout.fillWidth: true
                    Layout.preferredHeight: 74
                    radius: Theme.radiusMd
                    color: active ? Theme.accentFaint
                                  : cardMouse.containsMouse ? Theme.surfaceHover
                                                            : Theme.surfaceAlt
                    border.width: active ? 2 : 1
                    border.color: active ? Theme.accent : Theme.border

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space4
                        anchors.rightMargin: Theme.space4
                        spacing: Theme.space3

                        Rectangle {
                            Layout.alignment: Qt.AlignVCenter
                            width: 40
                            height: 40
                            radius: 20
                            color: languageCard.active ? Theme.accent : Theme.surface
                            border.width: 1
                            border.color: languageCard.active ? Theme.accentBorder : Theme.border

                            Text {
                                anchors.centerIn: parent
                                text: languageCard.modelData.key === "pt_BR" ? "PT" : "EN"
                                color: languageCard.active ? Theme.textOnAccent : Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                                font.weight: Font.Bold
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: languageCard.modelData.title
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSubtitle
                                font.weight: Font.DemiBold
                                textFormat: Text.PlainText
                            }

                            Text {
                                Layout.fillWidth: true
                                text: languageCard.modelData.note
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontMicro
                                textFormat: Text.PlainText
                            }
                        }

                        Rectangle {
                            Layout.alignment: Qt.AlignVCenter
                            width: 18
                            height: 18
                            radius: 9
                            color: "transparent"
                            border.width: 2
                            border.color: languageCard.active ? Theme.accent : Theme.borderStrong

                            Rectangle {
                                anchors.centerIn: parent
                                width: 8
                                height: 8
                                radius: 4
                                color: Theme.accent
                                visible: languageCard.active
                            }
                        }
                    }

                    MouseArea {
                        id: cardMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectedLanguage = languageCard.modelData.key
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: Theme.space1
                text: I18n.t("Veyra Studio uses this language for menus, dialogs, and the library.")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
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

                Item {
                    Layout.fillWidth: true
                }

                VButton {
                    text: I18n.t("Continue")
                    iconName: "chevron-right"
                    variant: "primary"
                    onClicked: root.confirm()
                }
            }
        }
    }
}
