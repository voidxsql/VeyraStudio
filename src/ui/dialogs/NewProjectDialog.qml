import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Dialog {
    id: root

    signal created()

    property string errorText: ""

    readonly property var presets: {
        App.settings.language
        return [
            { label: I18n.t("Portrait") + " · 1080 × 1920 (9:16)", width: 1080, height: 1920 },
            { label: I18n.t("Landscape") + " · 1920 × 1080 (16:9)", width: 1920, height: 1080 },
            { label: I18n.t("Square") + " · 1080 × 1080 (1:1)", width: 1080, height: 1080 },
            { label: I18n.t("Vertical 4:5") + " · 1080 × 1350", width: 1080, height: 1350 },
            { label: I18n.t("Custom"), width: 0, height: 0 }
        ]
    }
    readonly property var frameRates: [
        { value: 23.976, label: "23.976 fps" },
        { value: 24, label: "24 fps" },
        { value: 25, label: "25 fps" },
        { value: 29.97, label: "29.97 fps" },
        { value: 30, label: "30 fps" },
        { value: 50, label: "50 fps" },
        { value: 59.94, label: "59.94 fps" },
        { value: 60, label: "60 fps" }
    ]
    readonly property var sampleRates: [
        { value: 44100, label: "44.1 kHz" },
        { value: 48000, label: "48 kHz" },
        { value: 96000, label: "96 kHz" }
    ]

    width: 540
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay

    function indexForValue(options, value) {
        for (let i = 0; i < options.length; ++i) {
            if (Math.abs(options[i].value - value) < 0.001)
                return i
        }
        return 0
    }

    function syncPresetFromFields() {
        const width = parseInt(widthField.text, 10)
        const height = parseInt(heightField.text, 10)
        for (let i = 0; i < root.presets.length - 1; ++i) {
            if (root.presets[i].width === width && root.presets[i].height === height) {
                presetCombo.currentIndex = i
                return
            }
        }
        presetCombo.currentIndex = root.presets.length - 1
    }

    function submit() {
        errorText = ""
        const name = nameField.text.trim()
        if (name.length === 0) {
            errorText = "Enter a project name."
            nameField.forceActiveFocus()
            return
        }
        if (locationField.text.trim().length === 0) {
            errorText = "Choose a folder for the project file."
            return
        }

        const width = parseInt(widthField.text, 10)
        const height = parseInt(heightField.text, 10)
        if (isNaN(width) || isNaN(height)) {
            errorText = "Enter a valid canvas resolution."
            return
        }

        const frameRate = root.frameRates[frameRateCombo.currentIndex].value
        const sampleRate = root.sampleRates[sampleRateCombo.currentIndex].value
        const result = App.createProject(name, locationField.text.trim(), width, height,
                                         frameRate, sampleRate)
        if (!result.ok) {
            errorText = result.error || "The project could not be created."
            return
        }

        root.close()
        root.created()
    }

    onOpened: {
        errorText = ""
        nameField.text = I18n.t("Untitled Project")
        locationField.text = App.settings.defaultProjectDirectory
        widthField.text = "1080"
        heightField.text = "1920"
        presetCombo.currentIndex = 0
        frameRateCombo.currentIndex = indexForValue(root.frameRates, 30)
        sampleRateCombo.currentIndex = indexForValue(root.sampleRates, 48000)
        nameField.forceActiveFocus()
        nameField.selectAll()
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
            title: I18n.t("New project")
            subtitle: I18n.t("Choose a name, location, and canvas. You can change these later.")
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space4

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                FormLabel { text: I18n.t("Project name") }

                VTextField {
                    id: nameField
                    Layout.fillWidth: true
                    placeholderText: I18n.t("Untitled Project")
                    onAccepted: root.submit()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                FormLabel { text: I18n.t("Location") }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VTextField {
                        id: locationField
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Choose a folder")
                    }

                    VButton {
                        text: I18n.t("Browse")
                        iconName: "folder"
                        variant: "secondary"
                        onClicked: {
                            folderPicker.currentFolder = locationField.text.trim().length > 0
                                    ? App.toUrl(locationField.text)
                                    : App.defaultFolderUrl()
                            folderPicker.open()
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: {
                        const target = App.suggestedProjectPath(nameField.text, locationField.text)
                        return target.length > 0 ? target : ""
                    }
                    color: Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                FormLabel { text: I18n.t("Canvas preset") }

                VComboBox {
                    id: presetCombo
                    Layout.fillWidth: true
                    model: root.presets
                    textRole: "label"
                    onActivated: function(index) {
                        const preset = root.presets[index]
                        if (preset && preset.width > 0) {
                            widthField.text = preset.width
                            heightField.text = preset.height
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

                    FormLabel { text: I18n.t("Width") }

                    VTextField {
                        id: widthField
                        Layout.fillWidth: true
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 16; top: 7680 }
                        onTextEdited: root.syncPresetFromFields()
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Height") }

                    VTextField {
                        id: heightField
                        Layout.fillWidth: true
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 16; top: 7680 }
                        onTextEdited: root.syncPresetFromFields()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Frame rate") }

                    VComboBox {
                        id: frameRateCombo
                        Layout.fillWidth: true
                        model: root.frameRates
                        textRole: "label"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Audio sample rate") }

                    VComboBox {
                        id: sampleRateCombo
                        Layout.fillWidth: true
                        model: root.sampleRates
                        textRole: "label"
                    }
                }
            }

            FormError {
                Layout.fillWidth: true
                message: root.errorText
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
                    text: I18n.t("Cancel")
                    variant: "ghost"
                    onClicked: root.close()
                }

                VButton {
                    text: I18n.t("Create project")
                    iconName: "plus"
                    variant: "primary"
                    onClicked: root.submit()
                }
            }
        }
    }

    FolderDialog {
        id: folderPicker
        title: I18n.t("Choose project folder")
        onAccepted: locationField.text = App.toLocalPath(selectedFolder)
    }
}
