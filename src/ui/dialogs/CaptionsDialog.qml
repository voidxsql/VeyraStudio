import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

/// Caption workbench for one clip. It can transcribe the clip with a locally
/// installed Whisper engine, import/export SubRip, edit each cue and adjust the
/// shared caption style. Cues are stored on the clip, so preview and export
/// always show the same result.
Dialog {
    id: root

    property string clipId: ""
    property int tick: 0
    property var engine: ({})
    property string errorText: ""
    property string progressText: ""
    property bool transcribing: false

    readonly property var info: {
        root.tick
        if (!clipId || !App.timelineModel)
            return ({})
        return App.timelineModel.clipInfo(clipId)
    }
    readonly property var creative: info.creative || ({})
    readonly property var cues: creative.captions || []
    readonly property var captionStyle: creative.captionStyle || ({})
    readonly property bool captionsEnabled: captionStyle.enabled === true
    readonly property bool hasClip: info.clipId !== undefined && info.clipId.length > 0

    readonly property var languageOptions: {
        App.settings.language
        return [
            { key: "auto", label: I18n.t("Detect automatically") },
            { key: "pt", label: "Português" },
            { key: "en", label: "English" },
            { key: "es", label: "Español" },
            { key: "fr", label: "Français" }
        ]
    }

    function refresh() {
        tick++
        engine = App.captionEngineInfo()
        errorText = ""
    }

    function updateStyle(patch) {
        if (!hasClip)
            return
        const copy = {}
        for (const key in captionStyle)
            copy[key] = captionStyle[key]
        for (const key in patch)
            copy[key] = patch[key]
        App.setCaptionStyle(clipId, copy)
        tick++
    }

    function generate() {
        if (!hasClip || transcribing)
            return
        errorText = ""
        progressText = I18n.t("Preparing…")
        const result = App.startCaptions(clipId,
                                         languageOptions[Math.max(0, languageCombo.currentIndex)].key)
        if (!result.ok) {
            errorText = result.error || I18n.t("Transcription could not start.")
            progressText = ""
            return
        }
        transcribing = true
    }

    width: 660
    height: 620
    padding: 0
    modal: true
    focus: true
    closePolicy: transcribing ? Popup.NoAutoClose : Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay
    onOpened: refresh()

    Connections {
        target: App

        function onCaptionsProgress(message) {
            root.progressText = message
        }

        function onCaptionsFinished(ok, error, finishedClipId) {
            if (finishedClipId !== root.clipId)
                return
            root.transcribing = false
            root.progressText = ""
            root.tick++
            if (!ok)
                root.errorText = error
        }

        function onCreativeChanged() {
            root.tick++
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
            title: I18n.t("Automatic captions")
            subtitle: hasClip ? info.name : I18n.t("Select a clip on the timeline.")
            closable: !root.transcribing
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space5
            Layout.bottomMargin: Theme.space2
            spacing: Theme.space2

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space2

                Rectangle {
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    radius: Theme.radiusSm
                    color: root.engine.available === true ? Qt.alpha(Theme.success, 0.14)
                                                 : Qt.alpha(Theme.warning, 0.14)
                    border.width: 1
                    border.color: root.engine.available === true ? Qt.alpha(Theme.success, 0.45)
                                                        : Qt.alpha(Theme.warning, 0.45)

                    Icon {
                        anchors.centerIn: parent
                        name: root.engine.available === true ? "check" : "warning"
                        size: 15
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Text {
                        Layout.fillWidth: true
                        text: root.engine.available === true
                              ? I18n.t("Local speech engine ready")
                              : I18n.t("Speech engine not installed")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: root.engine.available === true
                              ? (root.engine.engine || "") + (root.engine.model
                                                     && root.engine.model.length > 0
                                                     ? " · " + root.engine.model : "")
                              : (root.engine.message || "")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                VComboBox {
                    id: languageCombo
                    Layout.preferredWidth: 168
                    model: root.languageOptions
                    textRole: "label"
                    enabled: !root.transcribing
                }

                VButton {
                    variant: "primary"
                    text: root.transcribing ? I18n.t("Transcribing…") : I18n.t("Transcribe")
                    iconName: "text"
                    iconSize: 14
                    enabled: root.hasClip && root.engine.available === true
                             && !root.transcribing
                    onClicked: root.generate()
                }
            }

            Text {
                Layout.fillWidth: true
                visible: root.progressText.length > 0
                text: root.progressText
                color: Theme.accentHover
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }

            Text {
                Layout.fillWidth: true
                visible: root.errorText.length > 0
                text: root.errorText
                color: Theme.danger
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space2

                VButton {
                    compact: true
                    variant: "secondary"
                    text: I18n.t("Import .srt")
                    iconName: "import"
                    iconSize: 13
                    enabled: root.hasClip && !root.transcribing
                    onClicked: importDialog.open()
                }

                VButton {
                    compact: true
                    variant: "secondary"
                    text: I18n.t("Export .srt")
                    iconName: "save"
                    iconSize: 13
                    enabled: root.hasClip && root.cues.length > 0
                    onClicked: exportDialog.open()
                }

                VSwitch {
                    text: I18n.t("Show captions")
                    checked: root.captionsEnabled
                    enabled: root.hasClip && root.cues.length > 0
                    onToggled: {
                        App.setCaptionsEnabled(root.clipId, checked)
                        root.tick++
                    }
                }

                Text {
                    text: I18n.t("Show captions")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                }

                Item { Layout.fillWidth: true }

                VButton {
                    compact: true
                    variant: "ghost"
                    text: I18n.t("Clear")
                    iconName: "trash"
                    iconSize: 13
                    enabled: root.hasClip && root.cues.length > 0 && !root.transcribing
                    onClicked: {
                        App.clearCaptions(root.clipId)
                        root.tick++
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space5
            Layout.rightMargin: Theme.space5
            Layout.topMargin: Theme.space2
            spacing: Theme.space2

            Text {
                text: I18n.t("Size")
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }

            VSlider {
                Layout.fillWidth: true
                from: 24
                to: 120
                stepSize: 1
                value: root.captionStyle.fontSize !== undefined ? root.captionStyle.fontSize : 54
                enabled: root.hasClip && root.cues.length > 0
                onPressedChanged: if (!pressed && root.hasClip)
                                      root.updateStyle({ fontSize: Math.round(value) })
            }

            Text {
                text: I18n.t("Position")
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }

            VSlider {
                Layout.preferredWidth: 150
                from: 0.5
                to: 1.0
                stepSize: 0.01
                value: root.captionStyle.positionY !== undefined
                       ? root.captionStyle.positionY : 0.86
                enabled: root.hasClip && root.cues.length > 0
                onPressedChanged: if (!pressed && root.hasClip)
                                      root.updateStyle({ positionY: value })
            }

            Text {
                text: I18n.t("Box")
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }

            VSwitch {
                text: I18n.t("Box")
                checked: root.captionStyle.backgroundOpacity !== undefined
                         && root.captionStyle.backgroundOpacity > 0.01
                enabled: root.hasClip && root.cues.length > 0
                onToggled: root.updateStyle({ backgroundOpacity: checked ? 0.45 : 0 })
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: cueList
                anchors.fill: parent
                anchors.leftMargin: Theme.space4
                anchors.rightMargin: Theme.space4
                anchors.topMargin: Theme.space2
                anchors.bottomMargin: Theme.space2
                clip: true
                spacing: 4
                model: root.cues
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    required property int index
                    required property var modelData

                    width: ListView.view.width
                    height: 46
                    radius: Theme.radiusSm
                    color: cueMouse.containsMouse ? Theme.surfaceHover : Theme.surfaceAlt

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space2
                        anchors.rightMargin: Theme.space2
                        spacing: Theme.space2

                        Text {
                            Layout.preferredWidth: 92
                            text: App.timelineModel
                                  ? App.timelineModel.timecode(modelData.startFrame) : ""
                            color: Theme.textMuted
                            font.family: Theme.monoFamily
                            font.pixelSize: Theme.fontMicro
                        }

                        TextField {
                            Layout.fillWidth: true
                            text: modelData.text
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            selectByMouse: true
                            background: Item {}
                            onEditingFinished: {
                                if (text !== modelData.text) {
                                    App.updateCaptionCue(root.clipId, index, text)
                                    root.tick++
                                }
                            }
                        }

                        VIconButton {
                            compact: true
                            iconName: "trash"
                            iconSize: 13
                            tooltip: I18n.t("Remove cue")
                            onClicked: {
                                App.removeCaptionCue(root.clipId, index)
                                root.tick++
                            }
                        }
                    }

                    MouseArea {
                        id: cueMouse
                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        hoverEnabled: true
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                width: parent.width - Theme.space8
                spacing: Theme.space2
                visible: root.cues.length === 0

                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "text"
                    size: 26
                    iconOpacity: 0.4
                }

                Text {
                    width: parent.width
                    text: root.transcribing ? I18n.t("Transcribing the selected clip…")
                                            : I18n.t("Transcribe this clip or import an .srt file.")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space4
            spacing: Theme.space2

            Text {
                Layout.fillWidth: true
                text: root.cues.length + " " + I18n.t("cues")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }

            VButton {
                compact: true
                text: I18n.t("Close")
                onClicked: root.close()
            }
        }
    }

    FileDialog {
        id: importDialog
        title: I18n.t("Import subtitles")
        fileMode: FileDialog.OpenFile
        nameFilters: [I18n.t("SubRip subtitles") + " (*.srt)", I18n.t("All files") + " (*)"]
        onAccepted: {
            const result = App.importCaptions(root.clipId, selectedFile)
            if (!result.ok)
                root.errorText = result.error || I18n.t("The subtitles could not be imported.")
            root.tick++
        }
    }

    FileDialog {
        id: exportDialog
        title: I18n.t("Export subtitles")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "srt"
        nameFilters: [I18n.t("SubRip subtitles") + " (*.srt)"]
        onAccepted: {
            const result = App.exportCaptions(root.clipId, selectedFile)
            if (!result.ok)
                root.errorText = result.error || I18n.t("The subtitles could not be exported.")
        }
    }
}
