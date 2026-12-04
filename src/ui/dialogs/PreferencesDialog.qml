import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Dialog {
    id: root

    readonly property var themeOptions: {
        // Referencing the language makes the labels re-localise when the user
        // switches between Portuguese and English.
        App.settings.language
        return [
            { key: "dark", label: I18n.t("Veyra Dark") },
            { key: "midnight", label: I18n.t("Veyra Midnight") },
            { key: "pink-light", label: I18n.t("Pink Light") },
            { key: "pink-dark", label: I18n.t("Pink Dark") },
            { key: "blue-light", label: I18n.t("Blue Light") },
            { key: "blue-dark", label: I18n.t("Blue Dark") },
            { key: "red-light", label: I18n.t("Red Light") },
            { key: "red-dark", label: I18n.t("Red Dark") },
            { key: "green-dark", label: I18n.t("Green Dark") }
        ]
    }
    readonly property var languageOptions: [
        { key: "pt_BR", label: "Português (Brasil)" },
        { key: "en", label: "English" }
    ]
    readonly property var densityOptions: {
        App.settings.language
        return [
            { key: "comfortable", label: I18n.t("Comfortable") },
            { key: "compact", label: I18n.t("Compact") }
        ]
    }

    width: 600
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay

    function indexForKey(options, key) {
        for (let i = 0; i < options.length; ++i) {
            if (options[i].key === key)
                return i
        }
        return 0
    }

    function syncFromSettings() {
        themeCombo.currentIndex = root.indexForKey(root.themeOptions, App.settings.theme)
        languageCombo.currentIndex = root.indexForKey(root.languageOptions, App.settings.language)
        densityCombo.currentIndex = root.indexForKey(root.densityOptions, App.settings.uiDensity)
        directoryField.text = App.settings.defaultProjectDirectory
        reopenSwitch.checked = App.settings.reopenLastProject
        probeSwitch.checked = App.settings.probeMediaMetadata
        confirmSwitch.checked = App.settings.confirmBeforeClosing
    }

    onOpened: {
        root.syncFromSettings()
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
            title: I18n.t("Preferences")
            subtitle: I18n.t("Application-wide behavior. Changes apply immediately and persist.")
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space4

            SectionLabel { text: I18n.t("Appearance") }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Theme") }

                    VComboBox {
                        id: themeCombo
                        Layout.fillWidth: true
                        model: root.themeOptions
                        textRole: "label"
                        onActivated: function(index) {
                            App.settings.theme = root.themeOptions[index].key
                        }

                        // The labels are rebuilt when the language changes, which
                        // resets the model index. Re-select the live theme after
                        // the new model has been installed.
                        Connections {
                            target: root
                            function onThemeOptionsChanged() {
                                Qt.callLater(function() {
                                    themeCombo.currentIndex =
                                        root.indexForKey(root.themeOptions, App.settings.theme)
                                })
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Interface density") }

                    VComboBox {
                        id: densityCombo
                        Layout.fillWidth: true
                        model: root.densityOptions
                        textRole: "label"
                        onActivated: function(index) {
                            App.settings.uiDensity = root.densityOptions[index].key
                        }

                        Connections {
                            target: root
                            function onDensityOptionsChanged() {
                                Qt.callLater(function() {
                                    densityCombo.currentIndex =
                                        root.indexForKey(root.densityOptions,
                                                         App.settings.uiDensity)
                                })
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Language") }

                    VComboBox {
                        id: languageCombo
                        Layout.fillWidth: true
                        model: root.languageOptions
                        textRole: "label"
                        onActivated: function(index) {
                            App.settings.language = root.languageOptions[index].key
                        }
                    }
                }

                Item { Layout.fillWidth: true }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: Theme.space1
                Layout.bottomMargin: Theme.space1
                Layout.preferredHeight: 1
                color: Theme.divider
            }

            SectionLabel { text: I18n.t("Projects") }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                FormLabel { text: I18n.t("Default project folder") }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VTextField {
                        id: directoryField
                        Layout.fillWidth: true
                        readOnly: true
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    VButton {
                        text: I18n.t("Browse")
                        iconName: "folder"
                        variant: "secondary"
                        onClicked: {
                            folderPicker.currentFolder = App.defaultFolderUrl()
                            folderPicker.open()
                        }
                    }

                    VButton {
                        text: I18n.t("Reset")
                        variant: "ghost"
                        tooltip: I18n.t("Use the system default folder")
                        onClicked: {
                            App.settings.defaultProjectDirectory = ""
                            directoryField.text = App.settings.defaultProjectDirectory
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space3

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Reopen the last project on launch")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            textFormat: Text.PlainText
                        }

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Restore the most recently opened project when Veyra Studio starts.")
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                        }
                    }

                    VSwitch {
                        id: reopenSwitch
                        Layout.alignment: Qt.AlignVCenter
                        onToggled: App.settings.reopenLastProject = checked
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space3

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Read media metadata on import")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            textFormat: Text.PlainText
                        }

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Use FFmpeg to read duration, resolution, codecs, and audio from imported files.")
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                        }
                    }

                    VSwitch {
                        id: probeSwitch
                        Layout.alignment: Qt.AlignVCenter
                        onToggled: App.settings.probeMediaMetadata = checked
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space3

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Confirm before quitting with unsaved changes")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            textFormat: Text.PlainText
                        }

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Ask before quitting the application when the current project has unsaved edits.")
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                        }
                    }

                    VSwitch {
                        id: confirmSwitch
                        Layout.alignment: Qt.AlignVCenter
                        onToggled: App.settings.confirmBeforeClosing = checked
                    }
                }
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
                    text: I18n.t("Reset to defaults")
                    iconName: "sliders"
                    variant: "ghost"
                    onClicked: {
                        App.settings.resetToDefaults()
                        root.syncFromSettings()
                    }
                }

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

    FolderDialog {
        id: folderPicker
        title: I18n.t("Choose default project folder")
        onAccepted: {
            App.settings.defaultProjectDirectory = App.toLocalPath(selectedFolder)
            directoryField.text = App.settings.defaultProjectDirectory
        }
    }

    Connections {
        target: App.settings

        function onThemeChanged() {
            themeCombo.currentIndex = root.indexForKey(root.themeOptions, App.settings.theme)
        }

        function onLanguageChanged() {
            languageCombo.currentIndex = root.indexForKey(root.languageOptions,
                                                         App.settings.language)
        }

        function onUiDensityChanged() {
            densityCombo.currentIndex = root.indexForKey(root.densityOptions, App.settings.uiDensity)
        }

        function onDefaultProjectDirectoryChanged() {
            directoryField.text = App.settings.defaultProjectDirectory
        }

        function onReopenLastProjectChanged() {
            reopenSwitch.checked = App.settings.reopenLastProject
        }

        function onProbeMediaMetadataChanged() {
            probeSwitch.checked = App.settings.probeMediaMetadata
        }

        function onConfirmBeforeClosingChanged() {
            confirmSwitch.checked = App.settings.confirmBeforeClosing
        }
    }
}
