import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Dialog {
    id: root

    signal updated()

    property string errorText: ""
    property var fpsModel: []

    readonly property var baseFrameRates: [
        { value: 23.976, label: "23.976 fps" },
        { value: 24, label: "24 fps" },
        { value: 25, label: "25 fps" },
        { value: 29.97, label: "29.97 fps" },
        { value: 30, label: "30 fps" },
        { value: 50, label: "50 fps" },
        { value: 59.94, label: "59.94 fps" },
        { value: 60, label: "60 fps" }
    ]
    readonly property var sampleRateModel: [
        { value: 44100, label: "44.1 kHz" },
        { value: 48000, label: "48 kHz" },
        { value: 96000, label: "96 kHz" }
    ]

    width: 520
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay

    function formatRate(value) {
        let text = value.toFixed(3)
        while (text.endsWith("0"))
            text = text.slice(0, -1)
        if (text.endsWith("."))
            text = text.slice(0, -1)
        return text + " fps"
    }

    function buildFpsModel(currentRate) {
        const options = []
        let found = false
        for (let i = 0; i < root.baseFrameRates.length; ++i) {
            const option = root.baseFrameRates[i]
            if (Math.abs(option.value - currentRate) < 0.001)
                found = true
            options.push(option)
        }
        if (!found) {
            options.push({ value: currentRate, label: root.formatRate(currentRate) })
        }
        options.sort(function(a, b) { return a.value - b.value })
        return options
    }

    function indexForRate(currentRate) {
        for (let i = 0; i < root.fpsModel.length; ++i) {
            if (Math.abs(root.fpsModel[i].value - currentRate) < 0.001)
                return i
        }
        return 0
    }

    function indexForSampleRate(currentRate) {
        for (let i = 0; i < root.sampleRateModel.length; ++i) {
            if (root.sampleRateModel[i].value === currentRate)
                return i
        }
        return 0
    }

    function syncModels() {
        if (!App.project)
            return
        const settings = App.project.settings
        root.fpsModel = root.buildFpsModel(settings.frameRate)
        const rateIndex = root.indexForRate(settings.frameRate)
        const sampleIndex = root.indexForSampleRate(settings.audioSampleRate)
        frameRateCombo.currentIndex = rateIndex
        sampleRateCombo.currentIndex = sampleIndex
        Qt.callLater(function() {
            frameRateCombo.currentIndex = rateIndex
            sampleRateCombo.currentIndex = sampleIndex
        })
    }

    function submit() {
        errorText = ""
        if (!App.project)
            return

        const name = nameField.text.trim()
        if (name.length === 0) {
            errorText = "Project name cannot be empty."
            nameField.forceActiveFocus()
            return
        }
        const width = parseInt(widthField.text, 10)
        const height = parseInt(heightField.text, 10)
        if (isNaN(width) || isNaN(height)) {
            errorText = "Enter a valid canvas resolution."
            return
        }

        const frameRate = root.fpsModel[frameRateCombo.currentIndex].value
        const sampleRate = root.sampleRateModel[sampleRateCombo.currentIndex].value
        const result = App.updateProjectSettings(name, width, height, frameRate, sampleRate)
        if (!result.ok) {
            errorText = result.error || "The project settings could not be updated."
            return
        }

        root.close()
        root.updated()
    }

    onOpened: {
        errorText = ""
        if (!App.project)
            return
        const settings = App.project.settings
        nameField.text = App.project.name
        widthField.text = String(settings.width)
        heightField.text = String(settings.height)
        root.syncModels()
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
            title: I18n.t("Project settings")
            subtitle: I18n.t("Canvas and timing for this project. Media is never re-encoded.")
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
                    onAccepted: root.submit()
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
                        model: root.fpsModel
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
                        model: root.sampleRateModel
                        textRole: "label"
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: fileInfo.implicitHeight + Theme.space4
                radius: Theme.radiusSm
                color: Theme.surfaceAlt
                border.width: 1
                border.color: Theme.border

                ColumnLayout {
                    id: fileInfo
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.space3
                    spacing: Theme.space1

                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("File")
                        value: App.filePath.length > 0 ? App.filePath : "Not saved yet"
                        labelWidth: 44
                        wrap: true
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Format")
                        value: "Veyra project · v" + App.projectFormatVersion
                        labelWidth: 44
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
                    text: I18n.t("Apply settings")
                    iconName: "check"
                    variant: "primary"
                    onClicked: root.submit()
                }
            }
        }
    }
}
