import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Veyra 1.0
import "../components"
import "../theme"

/// Concat-style preview: the canvas keeps every pixel it can, while the
/// transport below owns time, quality and the full-screen toggle.
Rectangle {
    id: root

    /// The viewport shows real composited timeline frames until the playhead
    /// reaches a gap or the project has no clips.
    property bool hasPreviewContent: App.playback !== null && App.playback.hasFrame
    property bool showSafeArea: false
    property alias previewSurface: previewSurface
    /// Clip currently selected on the timeline, supplied by Main.qml. It powers
    /// direct manipulation of text and transforms on the canvas.
    property string selectedClipId: ""
    /// Bumped whenever the creative document changes so the bindings below
    /// re-read `clipInfo` (a function call is not reactive on its own).
    property int creativeTick: 0

    signal fullscreenRequested()

    readonly property real projectWidth: App.project ? App.project.settings.width : 1080
    readonly property real projectHeight: App.project ? App.project.settings.height : 1920
    readonly property real aspect: projectHeight > 0 ? projectWidth / projectHeight : 0.5625
    readonly property bool compactCanvas: canvasFrame.height < 260
    readonly property bool hasTimeline: App.project ? App.project.hasTimelineContent : false
    readonly property int durationFrames: App.playback ? App.playback.durationFrames : 0
    readonly property int positionFrame: App.playback ? App.playback.positionFrame : 0
    readonly property real progress: durationFrames > 0
                                      ? Math.max(0, Math.min(1, positionFrame / durationFrames))
                                      : 0

    readonly property var selectedClipInfo: {
        root.creativeTick
        if (selectedClipId.length === 0 || !App.timelineModel)
            return null
        return App.timelineModel.clipInfo(selectedClipId)
    }
    readonly property var selectedCreative: selectedClipInfo && selectedClipInfo.creative
                                            ? selectedClipInfo.creative : ({})
    readonly property bool selectedTextEnabled: !!(selectedCreative.text
                                                   && selectedCreative.text.enabled)
    readonly property bool selectedTransformEnabled: !!(selectedCreative.transform
                                                        && selectedCreative.transform.enabled)
    readonly property bool canDragOnCanvas: selectedTextEnabled || selectedTransformEnabled
    readonly property string selectedTextContent: selectedCreative.text
                                                   ? (selectedCreative.text.text || "") : ""

    function seekToFrame(frame) {
        if (!App.timelineModel)
            return
        App.timelineModel.playheadFrame = Math.max(0, Math.min(durationFrames, Math.round(frame)))
    }

    function addTextToSelectedClip() {
        if (selectedClipId.length === 0)
            return
        const layer = selectedCreative.text || ({})
        layer.enabled = true
        if (!layer.text || layer.text.length === 0)
            layer.text = I18n.t("Your text")
        if (layer.positionX === undefined)
            layer.positionX = 0.5
        if (layer.positionY === undefined)
            layer.positionY = 0.5
        App.setClipText(selectedClipId, layer)
        // Bring the playhead onto the clip so the new text is visible at once.
        if (App.timelineModel && selectedClipInfo) {
            const position = App.timelineModel.playheadFrame
            if (position < selectedClipInfo.startFrame || position >= selectedClipInfo.endFrame)
                App.timelineModel.playheadFrame = selectedClipInfo.startFrame
        }
        App.showToast(I18n.t("Text added. Drag it on the preview to position it."), "success")
    }

    function commitCanvasDrag(dx, dy) {
        if (selectedClipId.length === 0)
            return
        if (selectedTextEnabled) {
            const layer = selectedCreative.text || ({})
            const baseX = layer.positionX !== undefined ? layer.positionX : 0.5
            const baseY = layer.positionY !== undefined ? layer.positionY : 0.85
            layer.positionX = Math.max(-0.5, Math.min(1.5, baseX + dx))
            layer.positionY = Math.max(-0.5, Math.min(1.5, baseY + dy))
            App.setClipText(selectedClipId, layer)
        } else if (selectedTransformEnabled) {
            const transform = selectedCreative.transform || ({})
            const baseX = transform.positionX !== undefined ? transform.positionX : 0
            const baseY = transform.positionY !== undefined ? transform.positionY : 0
            transform.positionX = Math.max(-1, Math.min(1, baseX + dx))
            transform.positionY = Math.max(-1, Math.min(1, baseY + dy))
            App.setClipTransform(selectedClipId, transform)
        }
    }

    radius: Theme.radiusLg
    color: Theme.surface
    border.width: 1
    border.color: Theme.border
    clip: true

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------------
        // Header
        // ------------------------------------------------------------------
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            Layout.leftMargin: Theme.space3
            Layout.rightMargin: Theme.space2

            RowLayout {
                anchors.fill: parent
                spacing: Theme.space2

                Text {
                    text: I18n.t("Preview")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSubtitle
                    font.weight: Font.DemiBold
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: App.project
                          ? App.project.settings.resolutionLabel + " · "
                            + App.project.settings.frameRateLabel
                          : "—"
                    color: Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    textFormat: Text.PlainText
                }

                Text {
                    text: App.playback && App.playback.audioError.length > 0
                          ? I18n.t("Audio unavailable")
                          : App.project ? App.project.settings.audioSampleRateLabel
                                          + " " + I18n.t("Audio") : ""
                    color: App.playback && App.playback.audioError.length > 0
                           ? Theme.warning : Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    textFormat: Text.PlainText
                    ToolTip.visible: headerAudioHover.hovered
                    ToolTip.text: App.playback ? App.playback.audioError : ""
                    ToolTip.delay: 500

                    HoverHandler { id: headerAudioHover }
                }

                VIconButton {
                    compact: true
                    iconName: "safe-area"
                    iconSize: 15
                    tooltip: root.showSafeArea ? "Hide safe areas" : "Show safe areas"
                    onClicked: root.showSafeArea = !root.showSafeArea
                }
            }
        }

        // ------------------------------------------------------------------
        // Canvas
        // ------------------------------------------------------------------
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Rectangle {
                anchors.fill: parent
                color: Theme.bgDeep
            }

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.alpha(Theme.accent, 0.05) }
                    GradientStop { position: 0.52; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.alpha("#000000", 0.22) }
                }
            }

            Rectangle {
                id: canvasFrame
                anchors.centerIn: parent
                width: Math.min(parent.width - Theme.space6,
                                (parent.height - Theme.space5) * root.aspect)
                height: width / root.aspect
                radius: Theme.radiusSm
                color: Theme.canvas
                border.width: 1
                border.color: Qt.alpha(Theme.textPrimary, 0.10)
                clip: true

                Item {
                    id: previewSurface
                    anchors.fill: parent

                    Image {
                        anchors.fill: parent
                        source: App.previewSource
                        fillMode: Image.PreserveAspectFit
                        asynchronous: false
                        cache: false
                        smooth: true
                        visible: root.hasPreviewContent
                    }

                    MouseArea {
                        id: canvasMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: root.canDragOnCanvas ? Qt.SizeAllCursor
                                                          : Qt.PointingHandCursor

                        property bool dragging: false
                        property bool didDrag: false
                        property real pressX: 0
                        property real pressY: 0

                        onPressed: function(mouse) {
                            pressX = mouse.x
                            pressY = mouse.y
                            dragging = false
                            didDrag = false
                        }
                        onPositionChanged: function(mouse) {
                            if (!pressed || dragging)
                                return
                            if (Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) > 4) {
                                dragging = root.canDragOnCanvas
                                didDrag = dragging
                            }
                        }
                        onReleased: function(mouse) {
                            if (didDrag) {
                                root.commitCanvasDrag((mouse.x - pressX) / Math.max(1, width),
                                                      (mouse.y - pressY) / Math.max(1, height))
                                dragging = false
                            }
                        }
                        onClicked: {
                            if (!didDrag)
                                singleClickTimer.restart()
                        }
                        onDoubleClicked: {
                            singleClickTimer.stop()
                            root.fullscreenRequested()
                        }
                    }

                    // A single click toggles playback; waiting a moment lets a
                    // double-click open the full-screen preview instead.
                    Timer {
                        id: singleClickTimer
                        interval: 220
                        onTriggered: {
                            if (App.playback && root.hasTimeline)
                                App.playback.toggle()
                        }
                    }

                    // Live position feedback while dragging text or a transform.
                    Rectangle {
                        id: dragGhost
                        visible: canvasMouse.dragging
                        width: Math.min(previewSurface.width - 12, ghostLabel.implicitWidth + 22)
                        height: 30
                        radius: Theme.radiusSm
                        color: Qt.alpha(Theme.accent, 0.92)
                        border.width: 1
                        border.color: Theme.accentHover
                        z: 4
                        x: Math.max(6, Math.min(previewSurface.width - width - 6,
                                                canvasMouse.mouseX - width / 2))
                        y: Math.max(6, Math.min(previewSurface.height - height - 6,
                                                canvasMouse.mouseY - height / 2))

                        Text {
                            id: ghostLabel
                            anchors.centerIn: parent
                            width: parent.width - 14
                            text: root.selectedTextEnabled && root.selectedTextContent.length > 0
                                  ? root.selectedTextContent : I18n.t("Move")
                            color: Theme.textOnAccent
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                        }
                    }
                }

                // Title-safe and action-safe guides, toggled from the header.
                Item {
                    anchors.fill: parent
                    visible: root.showSafeArea

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: Math.min(parent.width, parent.height) * 0.05
                        color: "transparent"
                        border.width: 1
                        border.color: Qt.alpha(Theme.textPrimary, 0.30)
                    }

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: Math.min(parent.width, parent.height) * 0.10
                        color: "transparent"
                        border.width: 1
                        border.color: Qt.alpha(Theme.textPrimary, 0.18)
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        width: 1
                        height: parent.height * 0.12
                        color: Qt.alpha(Theme.textPrimary, 0.22)
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width * 0.12
                        height: 1
                        color: Qt.alpha(Theme.textPrimary, 0.22)
                    }
                }

                // Empty-project copy.
                Column {
                    id: emptyDetails
                    anchors.centerIn: parent
                    width: Math.min(parent.width - Theme.space8, 360)
                    spacing: Theme.space3
                    visible: !root.hasPreviewContent && !root.compactCanvas && !root.hasTimeline

                    AppLogo {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(54, parent.width * 0.18)
                        height: width
                    }

                    Text {
                        width: parent.width
                        text: App.project ? App.project.name : "Untitled Project"
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontHeading
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        maximumLineCount: 2
                        textFormat: Text.PlainText
                    }

                    Text {
                        width: parent.width
                        text: App.project ? App.project.settings.summary : ""
                        color: Theme.textMuted
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }

                    Item {
                        width: 1
                        height: Theme.space1
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: emptyLabel.implicitWidth + Theme.space4
                        height: 24
                        radius: Theme.radiusPill
                        color: Theme.accentFaint
                        border.width: 1
                        border.color: Theme.accentBorder

                        Text {
                            id: emptyLabel
                            anchors.centerIn: parent
                            text: I18n.t("EMPTY PROJECT")
                            color: Theme.accentHover
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            font.weight: Font.Bold
                            font.letterSpacing: 1.4
                        }
                    }

                    Text {
                        width: parent.width
                        text: I18n.t("Import media, then build your edit on the timeline.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }
                }

                Column {
                    anchors.centerIn: parent
                    spacing: Theme.space2
                    visible: !root.hasPreviewContent && !root.compactCanvas && root.hasTimeline

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: I18n.t("No frame at the playhead")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSubtitle
                        font.weight: Font.Medium
                        textFormat: Text.PlainText
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: I18n.t("Move the playhead over a clip to see its frame.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        textFormat: Text.PlainText
                    }
                }

                Column {
                    anchors.centerIn: parent
                    spacing: Theme.space2
                    visible: !root.hasPreviewContent && root.compactCanvas

                    AppLogo {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(30, canvasFrame.width * 0.28)
                        height: width
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: I18n.t("EMPTY")
                        color: Theme.textMuted
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        font.letterSpacing: 1.2
                    }
                }

                // Quick action: add a text layer to the selected clip without
                // leaving the preview. The text can then be dragged into place.
                Rectangle {
                    id: addTextButton
                    visible: root.selectedClipId.length > 0 && !root.selectedTextEnabled
                             && root.hasPreviewContent
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: Theme.space3
                    width: addTextRow.implicitWidth + Theme.space4
                    height: 30
                    radius: Theme.radiusPill
                    color: addTextMouse.containsMouse ? Theme.accent : Theme.surfaceRaised
                    border.width: 1
                    border.color: addTextMouse.containsMouse ? Theme.accentHover : Theme.borderStrong
                    z: 6

                    Behavior on color { ColorAnimation { duration: Theme.durFast } }

                    Row {
                        id: addTextRow
                        anchors.centerIn: parent
                        spacing: Theme.space2

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "text"
                            size: 14
                            color: addTextMouse.containsMouse ? Theme.textOnAccent
                                                              : Theme.iconColor
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: I18n.t("Add text")
                            color: addTextMouse.containsMouse ? Theme.textOnAccent
                                                             : Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                        }
                    }

                    MouseArea {
                        id: addTextMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.addTextToSelectedClip()
                    }
                }
            }
        }

        // ------------------------------------------------------------------
        // Transport
        // ------------------------------------------------------------------
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            color: Theme.surface

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.divider
            }

            // Scrub bar.
            Item {
                id: scrub
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 10

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    height: 3
                    radius: 2
                    color: Theme.surfaceAlt
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, scrub.width * root.progress)
                    height: 3
                    radius: 2
                    color: Theme.accent
                }

                Rectangle {
                    x: Math.max(0, Math.min(scrub.width - width, scrub.width * root.progress - width / 2))
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10
                    height: 10
                    radius: 5
                    color: Theme.accentHover
                    visible: root.durationFrames > 0
                }

                MouseArea {
                    anchors.fill: parent
                    enabled: root.durationFrames > 0
                    cursorShape: Qt.PointingHandCursor
                    onPressed: function(mouse) {
                        root.seekToFrame(mouse.x / Math.max(1, width) * root.durationFrames)
                    }
                    onPositionChanged: function(mouse) {
                        if (pressed)
                            root.seekToFrame(mouse.x / Math.max(1, width) * root.durationFrames)
                    }
                }
            }

            // Left: timecode pill.
            RowLayout {
                anchors.left: parent.left
                anchors.leftMargin: Theme.space3
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 4
                spacing: Theme.space2

                Rectangle {
                    Layout.preferredWidth: timecodeText.implicitWidth + Theme.space3
                    Layout.preferredHeight: 28
                    radius: Theme.radiusSm
                    color: Theme.surfaceAlt
                    border.width: 1
                    border.color: Theme.border

                    Text {
                        id: timecodeText
                        anchors.centerIn: parent
                        text: App.timelineModel
                              ? App.timelineModel.timecode(root.positionFrame)
                              : "00:00:00:00"
                        color: Theme.textPrimary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        textFormat: Text.PlainText
                    }
                }

                Text {
                    text: App.timelineModel
                          ? "/ " + App.timelineModel.timecode(root.durationFrames)
                          : ""
                    color: Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    textFormat: Text.PlainText
                }
            }

            // Centre: transport.
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 4
                spacing: Theme.space1

                VIconButton {
                    compact: true
                    iconName: "skip-back"
                    iconSize: 15
                    tooltip: I18n.t("Go to start (Home)")
                    enabled: root.durationFrames > 0
                    onClicked: root.seekToFrame(0)
                }

                VIconButton {
                    compact: true
                    iconName: "chevron-right"
                    iconSize: 14
                    rotation: 180
                    tooltip: I18n.t("Previous frame (Left)")
                    enabled: App.playback !== null
                    onClicked: App.playback.step(-1)
                }

                Rectangle {
                    id: playButton
                    width: 36
                    height: 36
                    radius: 18
                    color: playMouse.pressed ? Theme.accentPressed
                                            : playMouse.containsMouse ? Theme.accentHover
                                                                      : Theme.accent
                    opacity: root.durationFrames > 0 ? 1.0 : 0.42

                    Behavior on color { ColorAnimation { duration: Theme.durFast } }

                    Icon {
                        anchors.centerIn: parent
                        name: App.playback && App.playback.playing ? "pause" : "play"
                        size: 16
                        color: Theme.textOnAccent
                        iconOpacity: 0.95
                    }

                    MouseArea {
                        id: playMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        enabled: root.durationFrames > 0
                        onClicked: if (App.playback) App.playback.toggle()
                    }

                    ToolTip.visible: playMouse.containsMouse
                    ToolTip.text: App.playback && App.playback.playing ? "Pause (Space)" : "Play (Space)"
                    ToolTip.delay: 500
                }

                VIconButton {
                    compact: true
                    iconName: "chevron-right"
                    iconSize: 14
                    tooltip: I18n.t("Next frame (Right)")
                    enabled: App.playback !== null
                    onClicked: App.playback.step(1)
                }

                VIconButton {
                    compact: true
                    iconName: "skip-forward"
                    iconSize: 15
                    tooltip: I18n.t("Go to end (End)")
                    enabled: root.durationFrames > 0
                    onClicked: root.seekToFrame(Math.max(0, root.durationFrames - 1))
                }

                VIconButton {
                    compact: true
                    iconName: "stop"
                    iconSize: 12
                    tooltip: I18n.t("Stop")
                    enabled: root.durationFrames > 0
                    onClicked: {
                        if (App.playback)
                            App.playback.stop()
                        root.seekToFrame(0)
                    }
                }
            }

            // Right: quality and full screen.
            RowLayout {
                anchors.right: parent.right
                anchors.rightMargin: Theme.space3
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 4
                spacing: Theme.space2

                VIconButton {
                    id: volumeButton
                    compact: true
                    iconName: App.playback && App.playback.masterVolume <= 0.001
                              ? "mute" : "volume"
                    iconSize: 15
                    tooltip: I18n.t("Output volume")
                    onClicked: volumePopup.opened ? volumePopup.close() : volumePopup.open()

                    Popup {
                        id: volumePopup
                        x: -width + volumeButton.width
                        y: -height - 10
                        width: 228
                        padding: Theme.space3

                        background: Rectangle {
                            color: Theme.surfaceRaised
                            radius: Theme.radiusSm
                            border.width: 1
                            border.color: Theme.borderStrong
                        }

                        contentItem: ColumnLayout {
                            spacing: Theme.space2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space2

                                Text {
                                    text: I18n.t("Output volume")
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSmall
                                    font.weight: Font.DemiBold
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: Math.round((App.playback
                                                      ? App.playback.masterVolume : 1) * 100)
                                          + "%"
                                    color: Theme.textSecondary
                                    font.family: Theme.monoFamily
                                    font.pixelSize: Theme.fontMicro
                                }
                            }

                            Slider {
                                id: masterVolumeSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 1.5
                                stepSize: 0.01
                                value: App.playback ? App.playback.masterVolume : 1
                                onMoved: if (App.playback) App.playback.masterVolume = value
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space2

                                VButton {
                                    Layout.fillWidth: true
                                    compact: true
                                    variant: "ghost"
                                    text: App.playback && App.playback.masterVolume <= 0.001
                                          ? I18n.t("Unmute") : I18n.t("Mute")
                                    iconName: App.playback && App.playback.masterVolume <= 0.001
                                              ? "volume" : "mute"
                                    iconSize: 14
                                    onClicked: {
                                        if (!App.playback)
                                            return
                                        App.playback.masterVolume =
                                            App.playback.masterVolume > 0.001 ? 0 : 1
                                    }
                                }

                                VButton {
                                    Layout.fillWidth: true
                                    compact: true
                                    variant: "ghost"
                                    text: "100%"
                                    onClicked: if (App.playback) App.playback.masterVolume = 1
                                }
                            }
                        }
                    }
                }

                VComboBox {
                    id: qualityCombo
                    Layout.preferredWidth: 112
                    Layout.preferredHeight: Theme.controlHeightSmall
                    model: [I18n.t("Full"), I18n.t("Half"), I18n.t("Quarter")]
                    currentIndex: App.playback ? App.playback.quality : 0
                    onActivated: if (App.playback) App.playback.quality = currentIndex

                    // Re-localising rebuilds the model and resets the combo
                    // index; restore the live quality after the swap.
                    Connections {
                        target: App.settings
                        function onLanguageChanged() {
                            Qt.callLater(function() {
                                qualityCombo.currentIndex =
                                    App.playback ? App.playback.quality : 0
                            })
                        }
                    }
                }

                VIconButton {
                    compact: true
                    iconName: "fullscreen"
                    iconSize: 15
                    tooltip: I18n.t("Play full screen (F11)")
                    onClicked: root.fullscreenRequested()
                }
            }
        }
    }

    Connections {
        target: App

        function onCreativeChanged() {
            root.creativeTick++
        }
    }

    Shortcut {
        sequence: "F11"
        onActivated: root.fullscreenRequested()
    }
}
