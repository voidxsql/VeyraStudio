import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Dialog {
    id: root

    property string errorText: ""
    property bool cancelling: false
    property bool applyingPreset: false
    property var defaults: ({})

    readonly property bool exporting: App.exportService ? App.exportService.exporting : false
    readonly property real progress: App.exportService ? App.exportService.progress : 0
    readonly property int projectWidth: App.project ? App.project.settings.width : 1080
    readonly property int projectHeight: App.project ? App.project.settings.height : 1920
    readonly property real projectFps: App.project ? App.project.settings.frameRate : 30

    readonly property var resolutionOptions: {
        App.settings.language
        return [
            { label: I18n.t("Match project") + " · " + root.projectWidth + " × "
                     + root.projectHeight,
              width: root.projectWidth, height: root.projectHeight },
            { label: "1080p · 1920 × 1080", width: 1920, height: 1080 },
            { label: "720p · 1280 × 720", width: 1280, height: 720 },
            { label: I18n.t("Vertical 1080") + " · 1080 × 1920", width: 1080, height: 1920 },
            { label: I18n.t("Vertical 720") + " · 720 × 1280", width: 720, height: 1280 },
            { label: I18n.t("Square") + " · 1080 × 1080", width: 1080, height: 1080 },
            { label: "4K UHD · 3840 × 2160", width: 3840, height: 2160 }
        ]
    }
    readonly property var fpsOptions: {
        App.settings.language
        return [
            { label: I18n.t("Match project") + " · " + root.formatFps(root.projectFps),
              value: root.projectFps },
            { label: "23.976 fps", value: 23.976 },
            { label: "24 fps", value: 24 },
            { label: "25 fps", value: 25 },
            { label: "30 fps", value: 30 },
            { label: "50 fps", value: 50 },
            { label: "60 fps", value: 60 }
        ]
    }
    readonly property var qualityOptions: {
        App.settings.language
        return [
            { label: I18n.t("Draft") + " · " + I18n.t("fastest"), key: "draft" },
            { label: I18n.t("Standard") + " · " + I18n.t("balanced"), key: "standard" },
            { label: I18n.t("High") + " · " + I18n.t("quality"), key: "high" },
            { label: I18n.t("Master") + " · " + I18n.t("best"), key: "master" }
        ]
    }
    readonly property var rangeOptions: {
        App.settings.language
        return [
            { label: I18n.t("Entire timeline"), key: "all" },
            { label: I18n.t("From the playhead"), key: "playhead" }
        ]
    }
    readonly property var presetOptions: {
        App.settings.language
        const out = [{ id: "custom", label: I18n.t("Custom / manual"),
                       hint: I18n.t("Choose every setting yourself.") }]
        const list = App.exportService ? App.exportService.platformPresets() : []
        for (let i = 0; i < list.length; ++i)
            out.push(list[i])
        return out
    }

    function resolutionIndexFor(width, height) {
        for (let i = 0; i < root.resolutionOptions.length; ++i) {
            const option = root.resolutionOptions[i]
            if (option.width === width && option.height === height)
                return i
        }
        return 0
    }

    function fpsIndexFor(value) {
        if (value <= 0)
            return 0
        for (let i = 0; i < root.fpsOptions.length; ++i) {
            if (Math.abs(root.fpsOptions[i].value - value) < 0.01)
                return i
        }
        return 0
    }

    function qualityIndexFor(key) {
        for (let i = 0; i < root.qualityOptions.length; ++i) {
            if (root.qualityOptions[i].key === key)
                return i
        }
        return 1
    }

    function applyPreset(index) {
        const preset = root.presetOptions[index]
        if (!preset || preset.id === "custom")
            return
        root.applyingPreset = true
        resolutionCombo.currentIndex = root.resolutionIndexFor(preset.width, preset.height)
        fpsCombo.currentIndex = root.fpsIndexFor(preset.fps)
        qualityCombo.currentIndex = root.qualityIndexFor(preset.quality)
        root.applyingPreset = false
    }

    function formatFps(value) {
        let text = value.toFixed(3)
        while (text.endsWith("0"))
            text = text.slice(0, -1)
        if (text.endsWith("."))
            text = text.slice(0, -1)
        return text + " fps"
    }

    function sanitizedName() {
        const name = App.project ? App.project.name : "Untitled Project"
        return name.replace(/[\\/:*?"<>|]/g, "-")
    }

    function suggestedPath(extension) {
        const folder = App.toLocalPath(App.projectFolderUrl())
        const separator = folder.endsWith("/") ? "" : "/"
        return folder + separator + root.sanitizedName() + "." + extension
    }

    function syncDefaults() {
        root.defaults = App.exportDefaults()
        pathField.text = root.suggestedPath("mp4")
        presetCombo.currentIndex = 0
        resolutionCombo.currentIndex = 0
        fpsCombo.currentIndex = 0
        qualityCombo.currentIndex = 1
        rangeCombo.currentIndex = 0
        audioSwitch.checked = true
        root.errorText = ""
        root.cancelling = false
    }

    function selectedResolution() {
        return root.resolutionOptions[Math.max(0, resolutionCombo.currentIndex)]
    }

    function selectedFps() {
        return root.fpsOptions[Math.max(0, fpsCombo.currentIndex)].value
    }

    function selectedQuality() {
        return root.qualityOptions[Math.max(0, qualityCombo.currentIndex)].key
    }

    function exportRange() {
        const total = App.timelineModel ? App.timelineModel.durationFrames : 0
        if (rangeCombo.currentIndex === 1 && App.timelineModel) {
            return { start: App.timelineModel.playheadFrame, end: total }
        }
        return { start: 0, end: total }
    }

    function estimatedMegabytes() {
        const resolution = root.selectedResolution()
        const fps = root.selectedFps()
        const range = root.exportRange()
        const seconds = App.timelineModel ? App.timelineModel.framesToSeconds(range.end - range.start) : 0
        const quality = root.selectedQuality()
        const factor = quality === "draft" ? 0.045 : quality === "high" ? 0.11 : quality === "master" ? 0.18 : 0.075
        const bits = resolution.width * resolution.height * fps * factor * seconds
        return Math.max(0, bits / 8 / 1024 / 1024)
    }

    function startExport() {
        root.errorText = ""
        if (pathField.text.trim().length === 0) {
            root.errorText = "Choose where the file should be written."
            return
        }
        const resolution = root.selectedResolution()
        const range = root.exportRange()
        if (range.end <= range.start) {
            root.errorText = "There is nothing to export from the chosen range."
            return
        }
        const result = App.startExport({
            outputPath: pathField.text.trim(),
            width: resolution.width,
            height: resolution.height,
            fps: root.selectedFps(),
            quality: root.selectedQuality(),
            includeAudio: audioSwitch.checked,
            startFrame: range.start,
            endFrame: range.end
        })
        if (!result.ok) {
            root.errorText = result.error || "The export could not be started."
            return
        }
        root.cancelling = false
    }

    width: 620
    padding: 0
    modal: true
    focus: true
    closePolicy: root.exporting ? Popup.NoAutoClose : Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay

    onOpened: {
        if (!root.exporting)
            root.syncDefaults()
    }

    Connections {
        target: App.exportService

        function onFinished(ok, error, outputPath) {
            if (ok) {
                root.close()
            } else if (!root.cancelling && error.length > 0) {
                root.errorText = error
            }
            root.cancelling = false
        }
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
            title: I18n.t("Export video")
            subtitle: I18n.t("Rendered by the same engine as the preview, encoded with FFmpeg.")
            closable: !root.exporting
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space4
            enabled: !root.exporting

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                FormLabel { text: I18n.t("File") }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VTextField {
                        id: pathField
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Choose an output file")
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    VButton {
                        text: I18n.t("Browse")
                        iconName: "folder"
                        onClicked: {
                            exportFileDialog.currentFile = App.toUrl(pathField.text)
                            exportFileDialog.open()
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

                    FormLabel { text: I18n.t("Platform preset") }

                    VComboBox {
                        id: presetCombo
                        Layout.fillWidth: true
                        model: root.presetOptions
                        textRole: "label"
                        onActivated: root.applyPreset(currentIndex)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Preset detail") }

                    Text {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        verticalAlignment: Text.AlignVCenter
                        text: root.presetOptions[Math.max(0, presetCombo.currentIndex)]
                              ? root.presetOptions[Math.max(0, presetCombo.currentIndex)].hint : ""
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                        wrapMode: Text.WordWrap
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Resolution") }

                    VComboBox {
                        id: resolutionCombo
                        Layout.fillWidth: true
                        model: root.resolutionOptions
                        textRole: "label"
                        onActivated: if (!root.applyingPreset) presetCombo.currentIndex = 0
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Frame rate") }

                    VComboBox {
                        id: fpsCombo
                        Layout.fillWidth: true
                        model: root.fpsOptions
                        textRole: "label"
                        onActivated: if (!root.applyingPreset) presetCombo.currentIndex = 0
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Quality") }

                    VComboBox {
                        id: qualityCombo
                        Layout.fillWidth: true
                        model: root.qualityOptions
                        textRole: "label"
                        onActivated: if (!root.applyingPreset) presetCombo.currentIndex = 0
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FormLabel { text: I18n.t("Range") }

                    VComboBox {
                        id: rangeCombo
                        Layout.fillWidth: true
                        model: root.rangeOptions
                        textRole: "label"
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: I18n.t("Include audio")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Text {
                        text: I18n.t("Mix every audible track into the exported file.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }
                }

                VSwitch {
                    id: audioSwitch
                    checked: true
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.divider
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space2

                Text {
                    text: App.timelineModel
                          ? App.timelineModel.timecode(root.exportRange().end - root.exportRange().start)
                          : "00:00:00:00"
                    color: Theme.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                }

                Text {
                    text: I18n.t("·")
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontMicro
                }

                Text {
                    text: root.selectedResolution().width + " × " + root.selectedResolution().height
                    color: Theme.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                }

                Text {
                    text: I18n.t("·")
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontMicro
                }

                Text {
                    text: root.formatFps(root.selectedFps())
                    color: Theme.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: I18n.t("≈ ") + root.estimatedMegabytes().toFixed(1) + " MB"
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            spacing: Theme.space3
            visible: root.exporting

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: App.exportService ? App.exportService.status : "Exporting…"
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }

                Text {
                    text: Math.round(root.progress * 100) + "%"
                    color: Theme.accentHover
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontSmall
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 6
                radius: 3
                color: Theme.surfaceAlt

                Rectangle {
                    width: parent.width * Math.max(0, Math.min(1, root.progress))
                    height: parent.height
                    radius: parent.radius
                    color: Theme.accent
                    Behavior on width { NumberAnimation { duration: Theme.durFast } }
                }
            }

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: App.exportService
                          ? App.exportService.renderedFrames + " / " + App.exportService.totalFrames
                            + " frames"
                          : ""
                    color: Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                }

                Text {
                    text: App.exportService && App.exportService.estimatedRemainingMs >= 0
                          ? Math.ceil(App.exportService.estimatedRemainingMs / 1000) + " s left"
                          : ""
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.errorText.length > 0 ? 1 : 0
            color: Theme.divider
        }

        Text {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space6
            Layout.rightMargin: Theme.space6
            Layout.topMargin: root.errorText.length > 0 ? Theme.space3 : 0
            visible: root.errorText.length > 0
            text: root.errorText
            color: Theme.danger
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space6
            Layout.topMargin: Theme.space4
            spacing: Theme.space2

            Item { Layout.fillWidth: true }

            VButton {
                text: root.exporting ? I18n.t("Cancel export") : I18n.t("Close")
                variant: root.exporting ? "danger" : "ghost"
                onClicked: {
                    if (root.exporting) {
                        root.cancelling = true
                        App.cancelExport()
                    } else {
                        root.close()
                    }
                }
            }

            VButton {
                text: I18n.t("Export")
                iconName: "export"
                variant: "primary"
                enabled: !root.exporting && pathField.text.trim().length > 0
                onClicked: root.startExport()
            }
        }
    }

    FileDialog {
        id: exportFileDialog
        title: I18n.t("Export video")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "mp4"
        nameFilters: [
            "MP4 video (*.mp4)",
            "QuickTime video (*.mov)",
            "Matroska video (*.mkv)"
        ]
        onAccepted: pathField.text = App.toLocalPath(selectedFile)
    }
}
