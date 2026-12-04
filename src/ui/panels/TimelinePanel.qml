import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Rectangle {
    id: root

    property var timeline: App.project ? App.project.timelineModel : null
    property var selectedClipIds: []
    property string selectedTrackId: ""

    // Clip context menu state. The menu lives outside the delegate so it can
    // outlive a scroll and stay anchored to the window.
    property string contextClipId: ""
    property bool contextClipEnabled: true
    property string contextClipTrackId: ""
    property int contextClipVolume: 100
    property real contextClipFadeIn: 0
    property real contextClipFadeOut: 0
    property real contextClipNoise: 0
    readonly property var quickEffectIds: [
        "brightness", "contrast", "saturation", "vignette",
        "gaussianBlur", "sharpen", "filmGrain", "glow",
        "pixelate", "fade"
    ]

    readonly property string selectedClipId: selectedClipIds.length > 0
                                         ? selectedClipIds[selectedClipIds.length - 1] : ""
    readonly property real fps: timeline && timeline.fps > 0 ? timeline.fps : 30
    readonly property real pxPerFrame: timeline ? timeline.viewZoom / fps : 1
    readonly property real pxPerSecond: timeline ? timeline.viewZoom : 80
    readonly property int durationFrames: timeline ? timeline.durationFrames : 0
    readonly property real contentWidth: Math.max(scroller.width,
                                                  (Math.max(durationFrames, 1) / fps + 15) * pxPerSecond)
    readonly property int tickStepSeconds: pxPerSecond >= 64 ? 1
                                          : pxPerSecond >= 32 ? 2
                                          : pxPerSecond >= 16 ? 5 : 10

    signal selectionChanged(var clipIds)

    radius: Theme.radiusLg
    color: Theme.surface
    border.width: 1
    border.color: Theme.border
    clip: true

    function frameAtX(x) {
        if (!timeline)
            return 0
        return Math.max(0, Math.round(x / Math.max(0.0001, pxPerFrame)))
    }

    function xForFrame(frame) {
        return frame * pxPerFrame
    }

    function formatRuler(seconds) {
        const value = Math.max(0, Math.round(seconds))
        const minutes = Math.floor(value / 60)
        const rest = value % 60
        return (minutes < 10 ? "0" : "") + minutes + ":" + (rest < 10 ? "0" : "") + rest
    }

    function isSelected(clipId) {
        return selectedClipIds.indexOf(clipId) >= 0
    }

    function requestSelection(clipId, additive) {
        if (!clipId)
            return
        let ids = []
        if (additive) {
            ids = selectedClipIds.slice()
            const index = ids.indexOf(clipId)
            if (index >= 0)
                ids.splice(index, 1)
            else
                ids.push(clipId)
        } else if (!isSelected(clipId)) {
            ids = [clipId]
        } else {
            ids = selectedClipIds.slice()
        }
        root.selectionChanged(ids)
    }

    function zoomBy(factor, pivotX) {
        if (!timeline)
            return
        const anchor = pivotX === undefined ? scroller.width / 2 : pivotX
        const frame = frameAtX(scroller.contentX + anchor)
        const next = Math.max(8, Math.min(600, timeline.viewZoom * factor))
        timeline.viewZoom = next
        Qt.callLater(function() {
            scroller.contentX = Math.max(0, frame * next / root.fps - anchor)
        })
    }

    function splitSelection() {
        if (!timeline || selectedClipIds.length === 0)
            return
        const created = timeline.splitClips(selectedClipIds, timeline.playheadFrame)
        if (created.length > 0)
            root.selectionChanged([created[created.length - 1]])
    }

    function duplicateSelection() {
        if (!timeline || selectedClipIds.length === 0)
            return
        const created = timeline.duplicateClips(selectedClipIds)
        if (created.length > 0)
            root.selectionChanged(created)
    }

    function deleteSelection() {
        if (!timeline || selectedClipIds.length === 0)
            return
        if (timeline.removeClips(selectedClipIds))
            root.selectionChanged([])
    }

    function rippleDeleteSelection() {
        if (!timeline || selectedClipIds.length === 0)
            return
        if (timeline.removeClipsRipple(selectedClipIds))
            root.selectionChanged([])
    }

    function commitMove(clipId, anchorTrackId, targetTrackId, deltaFrames, moveIds) {
        if (!timeline || deltaFrames === 0 && anchorTrackId === targetTrackId)
            return
        if (!timeline.moveClips(moveIds, clipId, targetTrackId, deltaFrames)) {
            root.selectionChanged(moveIds)
        }
    }

    function transitionDuration() {
        return Math.max(6, Math.round(root.fps * 0.5))
    }

    function openClipMenu(clipId, globalPoint) {
        if (!timeline || !clipId)
            return
        root.contextClipId = clipId
        const info = timeline.clipInfo(clipId)
        root.contextClipEnabled = info.enabled !== false
        root.contextClipTrackId = info.trackId || ""
        root.contextClipVolume = Math.round((info.volume !== undefined ? info.volume : 1) * 100)
        root.contextClipFadeIn = info.fadeInSeconds !== undefined ? info.fadeInSeconds : 0
        root.contextClipFadeOut = info.fadeOutSeconds !== undefined ? info.fadeOutSeconds : 0
        root.contextClipNoise = info.noiseReduction !== undefined ? info.noiseReduction : 0
        clipMenu.popup(globalPoint.x, globalPoint.y)
    }

    function openAudioMenu(item) {
        root.openSecondaryMenu(audioMenu, item)
    }

    function setContextFade(fadeIn, fadeOut) {
        if (!root.timeline || root.contextClipId.length === 0)
            return
        root.timeline.setClipFade(root.contextClipId, fadeIn, fadeOut)
        root.contextClipFadeIn = fadeIn
        root.contextClipFadeOut = fadeOut
    }

    function toggleContextNoise() {
        if (!root.timeline || root.contextClipId.length === 0)
            return
        const next = root.contextClipNoise > 0.01 ? 0 : 0.6
        root.timeline.setClipNoiseReduction(root.contextClipId, next)
        root.contextClipNoise = next
    }

    function openVolumeMenu(item) {
        root.openSecondaryMenu(volumeMenu, item)
    }

    function setContextVolume(percent) {
        if (!root.timeline || root.contextClipId.length === 0)
            return
        root.timeline.setClipVolume(root.contextClipId, percent / 100)
        root.contextClipVolume = percent
    }

    function toggleContextClip() {
        if (!timeline || root.contextClipId.length === 0)
            return
        timeline.setClipEnabled(root.contextClipId, !root.contextClipEnabled)
    }

    function addContextEffect(effectId) {
        if (root.contextClipId.length === 0)
            return
        const result = App.addCreativeEffect(root.contextClipId, effectId)
        if (result && result.ok === false)
            App.showToast(result.error || "The effect could not be added.", "warning")
    }

    function applyContextTransition(type, side) {
        if (root.contextClipId.length === 0)
            return
        const result = App.setClipTransition(root.contextClipId, side || "in", type,
                                             root.transitionDuration())
        if (result && result.ok === false)
            App.showToast(result.error || "The transition could not be applied.", "warning")
    }

    function applyContextPreset(presetId) {
        if (root.contextClipId.length === 0)
            return
        const result = App.applyCreativePreset(root.contextClipId, presetId)
        if (result && result.ok === false)
            App.showToast(result.error || "The preset could not be applied.", "warning")
    }

    function effectLabel(effectId) {
        const catalog = App.creativeCatalog()
        const effects = catalog.effects || []
        for (let i = 0; i < effects.length; ++i) {
            if (effects[i].id === effectId)
                return effects[i].name
        }
        return effectId
    }

    function openSecondaryMenu(menu, item) {
        const point = item.mapToItem(root, item.width - 4, 0)
        menu.popup(point.x, point.y)
    }

    function openEffectMenu(item) {
        root.openSecondaryMenu(effectMenu, item)
    }

    function openTransitionMenu(item) {
        root.openSecondaryMenu(transitionMenu, item)
    }

    function openTextMenu(item) {
        root.openSecondaryMenu(textMenu, item)
    }

    function addContextPlainText() {
        if (root.contextClipId.length === 0)
            return
        const layer = {
            "enabled": true,
            "text": "Seu título aqui",
            "fontFamily": "Inter",
            "fontSize": 84,
            "fontWeight": 700,
            "color": "#FFFFFF",
            "alignment": "center",
            "positionX": 0.5,
            "positionY": 0.82,
            "shadowEnabled": true,
            "shadowColor": "#B4000000",
            "shadowBlur": 8,
            "shadowOffset": [3, 3]
        }
        App.setClipText(root.contextClipId, layer)
    }

    /// Handles creative payloads dropped onto a specific clip. Media assets are
    /// intentionally not accepted here so the lane drop area keeps its current
    /// "insert at pointer" behaviour.
    function handleClipDrop(clipId, payload) {
        if (!payload || !timeline)
            return false
        if (payload.indexOf("veyra-effect:") === 0) {
            root.addCreativeToClip(clipId, "effect", payload.substring(13))
            return true
        }
        if (payload.indexOf("veyra-transition:") === 0) {
            const body = payload.substring(17)
            const split = body.indexOf("|")
            const type = split >= 0 ? body.substring(0, split) : body
            const side = split >= 0 ? body.substring(split + 1) : "in"
            const result = App.setClipTransition(clipId, side || "in", type,
                                                 root.transitionDuration())
            if (result && result.ok === false)
                App.showToast(result.error || "The transition could not be applied.", "warning")
            return true
        }
        if (payload.indexOf("veyra-template:") === 0) {
            const presetId = payload.substring(15)
            const result = App.applyCreativePreset(clipId, presetId)
            if (result && result.ok === false)
                App.showToast(result.error || "The template could not be applied.", "warning")
            return true
        }
        if (payload.indexOf("veyra-text:") === 0) {
            const body = payload.substring(11)
            let data = null
            try {
                data = JSON.parse(body)
            } catch (error) {
                data = null
            }
            if (!data) {
                App.showToast("The text payload could not be read.", "warning")
                return true
            }
            if (data.presetId && data.presetId !== "__plain") {
                const presetResult = App.applyCreativePreset(clipId, data.presetId)
                if (presetResult && presetResult.ok === false) {
                    App.showToast(presetResult.error
                                  || "The text preset could not be applied.", "warning")
                    return true
                }
                // Keep the preset styling but honour the font and sample the
                // user chose in the Text tab before dragging.
                if (data.fontFamily || data.text) {
                    const state = App.creativeState(clipId)
                    if (state && state.creative) {
                        const layer = state.creative.text || {}
                        layer.enabled = true
                        if (data.fontFamily)
                            layer.fontFamily = data.fontFamily
                        if (data.text)
                            layer.text = data.text
                        App.setClipText(clipId, layer)
                    }
                }
                return true
            }
            const layer = data.layer || {}
            layer.enabled = true
            const result = App.setClipText(clipId, layer)
            if (result && result.ok === false)
                App.showToast(result.error || "The text layer could not be applied.", "warning")
            return true
        }
        return false
    }

    function addCreativeToClip(clipId, kind, id) {
        if (kind === "effect") {
            const result = App.addCreativeEffect(clipId, id)
            if (result && result.ok === false)
                App.showToast(result.error || "The effect could not be added.", "warning")
        }
    }

    onTimelineChanged: {
        Qt.callLater(function() {
            if (root.timeline)
                scroller.contentX = root.timeline.viewScrollX
        })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            Layout.leftMargin: Theme.space3
            Layout.rightMargin: Theme.space2

            RowLayout {
                anchors.fill: parent
                spacing: Theme.space2

                Text {
                    text: I18n.t("Timeline")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSubtitle
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 18
                    color: Theme.border
                }

                Rectangle {
                    Layout.preferredWidth: mainTab.implicitWidth + Theme.space3 * 2
                    Layout.preferredHeight: 28
                    radius: Theme.radiusSm
                    color: Theme.accentFaint
                    border.width: 1
                    border.color: Theme.accentBorder

                    Text {
                        id: mainTab
                        anchors.centerIn: parent
                        text: I18n.t("Main")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }
                }

                VIconButton {
                    id: tabAddButton
                    compact: true
                    iconName: "plus"
                    iconSize: 13
                    tooltip: I18n.t("Add a track")
                    onClicked: addTrackMenu.popup(tabAddButton, 0, tabAddButton.height + 2)
                }

                Item { Layout.fillWidth: true }

                Badge {
                    visible: root.timeline && root.timeline.clipCount > 0
                    text: root.timeline ? root.timeline.clipCount + " "
                                          + I18n.tp(root.timeline.clipCount, "clip", "clips") : ""
                    tone: "accent"
                }

                Badge {
                    visible: root.timeline
                    text: root.timeline ? root.timeline.trackCount + " "
                                          + I18n.t("tracks") : ""
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: "transparent"

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.divider
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space3
                anchors.rightMargin: Theme.space3
                spacing: Theme.space1

                Text {
                    Layout.preferredWidth: 88
                    text: root.timeline ? root.timeline.timecode(root.timeline.playheadFrame) : "00:00:00:00"
                    color: Theme.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    verticalAlignment: Text.AlignVCenter
                    textFormat: Text.PlainText
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 14
                    color: Theme.divider
                }

                VIconButton {
                    compact: true
                    iconName: App.playback && App.playback.playing ? "pause" : "play"
                    iconSize: 15
                    tooltip: App.playback && App.playback.playing ? "Pause (Space)" : "Play (Space)"
                    enabled: App.playback !== null && root.timeline && root.timeline.durationFrames > 0
                    onClicked: App.playback.toggle()
                }

                VIconButton {
                    compact: true
                    iconName: "stop"
                    iconSize: 13
                    tooltip: I18n.t("Stop")
                    enabled: App.playback !== null && root.timeline && root.timeline.durationFrames > 0
                    onClicked: App.playback.stop()
                }

                VButton {
                    compact: true
                    text: I18n.t("−1")
                    tooltip: I18n.t("Previous frame (Left)")
                    enabled: App.playback !== null
                    onClicked: App.playback.step(-1)
                }

                VButton {
                    compact: true
                    text: I18n.t("+1")
                    tooltip: I18n.t("Next frame (Right)")
                    enabled: App.playback !== null
                    onClicked: App.playback.step(1)
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 14
                    color: Theme.divider
                }

                VIconButton {
                    compact: true
                    iconName: "undo"
                    iconSize: 15
                    tooltip: root.timeline && root.timeline.undoText.length > 0
                             ? "Undo " + root.timeline.undoText + " (Ctrl+Z)" : "Undo (Ctrl+Z)"
                    enabled: root.timeline !== null && root.timeline.canUndo
                    onClicked: root.timeline.undo()
                }

                VIconButton {
                    compact: true
                    iconName: "redo"
                    iconSize: 15
                    tooltip: root.timeline && root.timeline.redoText.length > 0
                             ? "Redo " + root.timeline.redoText + " (Ctrl+Shift+Z)"
                             : "Redo (Ctrl+Shift+Z)"
                    enabled: root.timeline !== null && root.timeline.canRedo
                    onClicked: root.timeline.redo()
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 14
                    color: Theme.divider
                }

                VIconButton {
                    compact: true
                    iconName: "scissors"
                    iconSize: 15
                    tooltip: I18n.t("Split selected clips at playhead (S)")
                    enabled: root.timeline !== null && root.selectedClipIds.length > 0
                    onClicked: root.splitSelection()
                }

                VIconButton {
                    compact: true
                    iconName: "copy"
                    iconSize: 15
                    tooltip: I18n.t("Duplicate selected clips")
                    enabled: root.timeline !== null && root.selectedClipIds.length > 0
                    onClicked: root.duplicateSelection()
                }

                VIconButton {
                    compact: true
                    iconName: "trash"
                    iconSize: 15
                    danger: true
                    tooltip: I18n.t("Delete selected clips (Del)")
                    enabled: root.timeline !== null && root.selectedClipIds.length > 0
                    onClicked: root.deleteSelection()
                }

                VIconButton {
                    compact: true
                    iconName: "ripple-delete"
                    iconSize: 15
                    danger: true
                    tooltip: I18n.t("Ripple delete and close the gap (Shift+Del)")
                    enabled: root.timeline !== null && root.selectedClipIds.length > 0
                    onClicked: root.rippleDeleteSelection()
                }

                Item {
                    Layout.fillWidth: true
                }

                VIconButton {
                    id: addTrackButton
                    compact: true
                    iconName: "plus"
                    iconSize: 14
                    tooltip: I18n.t("Add a track")
                    enabled: root.timeline !== null
                    onClicked: addTrackMenu.popup(addTrackButton, 0, addTrackButton.height + 2)
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 14
                    color: Theme.divider
                }

                VIconButton {
                    compact: true
                    iconName: "minus"
                    iconSize: 14
                    tooltip: I18n.t("Zoom out")
                    enabled: root.timeline !== null && root.timeline.viewZoom > 8.5
                    onClicked: root.zoomBy(1 / 1.25)
                }

                Text {
                    Layout.preferredWidth: 38
                    text: root.timeline ? Math.round(root.timeline.viewZoom / 80 * 100) + "%" : "—"
                    color: Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                VIconButton {
                    compact: true
                    iconName: "plus"
                    iconSize: 14
                    tooltip: I18n.t("Zoom in")
                    enabled: root.timeline !== null && root.timeline.viewZoom < 599.5
                    onClicked: root.zoomBy(1.25)
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Row {
                anchors.fill: parent
                spacing: 0

                Item {
                    width: Theme.trackHeaderWidth
                    height: parent.height

                    Rectangle {
                        anchors.fill: parent
                        color: Theme.timelineBg
                    }

                    Column {
                        width: parent.width

                        Rectangle {
                            width: parent.width
                            height: Theme.rulerHeight
                            color: Theme.rulerBg

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: Theme.space3
                                anchors.verticalCenter: parent.verticalCenter
                                text: I18n.t("TRACKS")
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                font.weight: Font.DemiBold
                                font.letterSpacing: 1.1
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: Theme.border
                            }
                        }

                        Repeater {
                            model: root.timeline

                            Rectangle {
                                id: header
                                required property int index
                                required property string trackId
                                required property string name
                                required property string kind
                                required property bool trackVisible
                                required property bool muted
                                required property bool locked
                                required property int clipCount

                                width: Theme.trackHeaderWidth
                                height: Theme.trackRowHeight
                                color: root.selectedTrackId === trackId
                                       ? Theme.surfaceActive
                                       : index % 2 === 0 ? Theme.trackBg : Theme.trackAlt

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: 2
                                    color: root.selectedTrackId === trackId ? Theme.accent : "transparent"
                                }

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 1
                                    color: Theme.divider
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: root.selectedTrackId = header.trackId
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.space2
                                    anchors.rightMargin: Theme.space1
                                    spacing: Theme.space1

                                    Rectangle {
                                        Layout.preferredWidth: 22
                                        Layout.preferredHeight: 22
                                        radius: Theme.radiusXs
                                        color: Theme.surfaceAlt
                                        border.width: 1
                                        border.color: Theme.border
                                        opacity: header.locked ? 0.5 : 1.0

                                        Icon {
                                            anchors.centerIn: parent
                                            name: header.kind === "audio" ? "audio" : "video"
                                            size: 12
                                            iconOpacity: 0.65
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0

                                        Text {
                                            Layout.fillWidth: true
                                            text: header.name
                                            color: header.locked ? Theme.textMuted : Theme.textSecondary
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontSmall
                                            font.weight: Font.Medium
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: header.clipCount === 0 ? header.kind === "audio" ? "Audio · empty" : "Video · empty"
                                                                         : header.kind === "audio" ? "Audio · " + header.clipCount + " clip" + (header.clipCount === 1 ? "" : "s")
                                                                                                   : "Video · " + header.clipCount + " clip" + (header.clipCount === 1 ? "" : "s")
                                            color: Theme.textMuted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontMicro
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                        }
                                    }

                                    VIconButton {
                                        visible: header.kind === "video"
                                        compact: true
                                        iconSize: 12
                                        implicitWidth: 22
                                        implicitHeight: 22
                                        iconName: header.trackVisible ? "eye" : "eye-off"
                                        tooltip: header.trackVisible ? "Hide track" : "Show track"
                                        onClicked: root.timeline.setTrackVisible(header.trackId, !header.trackVisible)
                                    }

                                    VIconButton {
                                        compact: true
                                        iconSize: 12
                                        implicitWidth: 20
                                        implicitHeight: 22
                                        iconName: header.muted ? "mute" : "volume"
                                        tooltip: header.muted ? "Unmute track" : "Mute track"
                                        onClicked: root.timeline.setTrackMuted(header.trackId, !header.muted)
                                    }

                                    VIconButton {
                                        compact: true
                                        iconSize: 12
                                        implicitWidth: 20
                                        implicitHeight: 22
                                        iconName: header.locked ? "lock" : "unlock"
                                        tooltip: header.locked ? "Unlock track" : "Lock track"
                                        onClicked: root.timeline.setTrackLocked(header.trackId, !header.locked)
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    width: 1
                    height: parent.height
                    color: Theme.border
                }

                Flickable {
                    id: scroller
                    width: Math.max(0, parent.width - Theme.trackHeaderWidth - 1)
                    height: parent.height
                    contentWidth: root.contentWidth
                    contentHeight: height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickableDirection: Flickable.HorizontalFlick
                    onMovementEnded: if (root.timeline) root.timeline.viewScrollX = contentX
                    ScrollBar.horizontal: VScrollBar { policy: ScrollBar.AsNeeded }

                    WheelHandler {
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: function(event) {
                            if (event.modifiers & Qt.ControlModifier) {
                                root.zoomBy(event.angleDelta.y > 0 ? 1.25 : 0.8, event.x)
                                event.accepted = true
                            } else {
                                const delta = event.angleDelta.x !== 0 ? event.angleDelta.x
                                                                       : event.angleDelta.y
                                scroller.contentX = Math.max(0,
                                                             Math.min(scroller.contentWidth - scroller.width,
                                                                      scroller.contentX - delta))
                                event.accepted = true
                            }
                        }
                    }

                    Item {
                        id: lanesContent
                        width: scroller.contentWidth
                        height: scroller.height

                        Rectangle {
                            width: parent.width
                            height: Theme.rulerHeight
                            color: Theme.rulerBg
                        }

                        Rectangle {
                            y: Theme.rulerHeight - 1
                            width: parent.width
                            height: 1
                            color: Theme.border
                        }

                        Repeater {
                            model: Math.ceil((Math.max(root.durationFrames, 1) / root.fps + 15) / root.tickStepSeconds) + 1

                            Item {
                                x: index * root.tickStepSeconds * root.pxPerSecond
                                width: 1
                                height: Theme.rulerHeight

                                Rectangle {
                                    width: 1
                                    height: index % 5 === 0 ? 12 : 5
                                    y: Theme.rulerHeight - height
                                    color: index % 5 === 0 ? Theme.borderStrong : Theme.border
                                }

                                Text {
                                    visible: index % 5 === 0 || root.tickStepSeconds > 1
                                    x: index === 0 ? 10 : 5
                                    y: 3
                                    text: root.formatRuler(index * root.tickStepSeconds)
                                    color: Theme.textMuted
                                    font.family: Theme.monoFamily
                                    font.pixelSize: Theme.fontMicro
                                    textFormat: Text.PlainText
                                }
                            }
                        }

                        Repeater {
                            model: root.timeline

                            Item {
                                id: lane
                                required property int index
                                required property string trackId
                                required property string kind
                                required property bool locked

                                y: Theme.rulerHeight + index * Theme.trackRowHeight
                                width: lanesContent.width
                                height: Theme.trackRowHeight
                                clip: false

                                Rectangle {
                                    anchors.fill: parent
                                    color: index % 2 === 0 ? Theme.trackBg : Theme.trackAlt
                                    opacity: lane.locked ? 0.6 : 1.0
                                }

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 1
                                    color: Theme.divider
                                }

                                Repeater {
                                    model: root.timeline ? root.timeline.clipsForTrack(lane.trackId) : null

                                    Item {
                                        id: clip
                                        required property string clipId
                                        required property string assetId
                                        required property string name
                                        required property string mediaType
                                        required property int startFrame
                                        required property int endFrame
                                        required property int durationFrames
                                        required property bool missing
                                        required property real volume
                                        required property real speed
                                        required property real effectiveSpeed
                                        required property bool enabled
                                        required property int sourceInUs
                                        required property int sourceOutUs
                                        required property int effectCount
                                        required property bool hasTransition
                                        required property bool hasText
                                        required property bool hasMask
                                        required property bool speedCurve
                                        required property bool speedReverse

                                        readonly property bool selected: root.isSelected(clipId)
                                        property int dragDeltaFrames: 0
                                        property int dragTrackOffset: 0
                                        property int trimStartFrame: -1
                                        property int trimEndFrame: -1
                                        property int pressX: 0
                                        property int pressY: 0
                                        property int originStart: 0
                                        property int originEnd: 0
                                        property bool dragging: false
                                        property bool trimmingLeft: false
                                        property bool trimmingRight: false
                                        property var moveIds: []

                                        x: (trimStartFrame >= 0 ? trimStartFrame : startFrame + dragDeltaFrames) * root.pxPerFrame
                                        y: 4 + dragTrackOffset * Theme.trackRowHeight
                                        width: Math.max(3, ((trimEndFrame >= 0 ? trimEndFrame : endFrame + dragDeltaFrames)
                                                           - (trimStartFrame >= 0 ? trimStartFrame : startFrame + dragDeltaFrames)) * root.pxPerFrame)
                                        height: lane.height - 8
                                        z: dragging || trimmingLeft || trimmingRight ? 30 : (selected ? 4 : 2)

                                        Accessible.role: Accessible.ListItem
                                        Accessible.name: name + ", "
                                                         + root.timeline.timecode(startFrame) + " to "
                                                         + root.timeline.timecode(endFrame) + ", "
                                                         + mediaType
                                        Accessible.description: missing
                                                                ? "Source media is missing"
                                                                : "Timeline clip on " + root.timeline.trackIdForClip(clipId)
                                        Accessible.focusable: true
                                        Accessible.onPressAction: root.requestSelection(clipId, false)

                                        readonly property color clipTone: clip.mediaType === "audio"
                                                                          ? "#22C55E"
                                                                          : clip.mediaType === "image"
                                                                            ? "#14B8A6" : "#3B82F6"

                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusSm
                                            color: Qt.alpha(clip.clipTone, clip.selected ? 0.34 : 0.22)
                                            border.width: clip.selected ? 2 : 1
                                            border.color: clip.missing ? Theme.danger
                                                        : clip.selected ? Theme.accentHover
                                                        : Qt.alpha(clip.clipTone, 0.65)
                                            opacity: clip.dragging ? 0.88 : (clip.enabled ? 1.0 : 0.42)

                                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                        }

                                        // Concat-style type stripe on the left edge.
                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: 3
                                            radius: 2
                                            color: clip.clipTone
                                        }

                                        // Transition ramps: a real marker for the
                                        // composited in/out transition.
                                        Rectangle {
                                            visible: clip.hasTransition
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: Math.min(parent.width * 0.3, 18)
                                            radius: Theme.radiusSm
                                            gradient: Gradient {
                                                GradientStop { position: 0.0; color: Qt.alpha(Theme.warning, 0.55) }
                                                GradientStop { position: 1.0; color: "transparent" }
                                            }
                                        }

                                        Rectangle {
                                            visible: clip.hasTransition
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: Math.min(parent.width * 0.3, 18)
                                            radius: Theme.radiusSm
                                            gradient: Gradient {
                                                GradientStop { position: 0.0; color: "transparent" }
                                                GradientStop { position: 1.0; color: Qt.alpha(Theme.warning, 0.55) }
                                            }
                                        }

                                        // Beat markers mapped from source time onto
                                        // the clip's output range.
                                        Canvas {
                                            id: beatCanvas
                                            anchors.fill: parent
                                            anchors.topMargin: 18
                                            onPaint: {
                                                const ctx = getContext("2d")
                                                ctx.clearRect(0, 0, width, height)
                                                if (width <= 0 || height <= 0)
                                                    return
                                                const data = App.clipBeats(clip.clipId)
                                                const markers = data.markers || []
                                                if (markers.length === 0)
                                                    return
                                                const duration = Math.max(1, clip.durationFrames)
                                                ctx.strokeStyle = Qt.rgba(0.98, 0.72, 0.25, 0.85)
                                                ctx.lineWidth = 1
                                                for (let i = 0; i < markers.length; ++i) {
                                                    const fraction = (markers[i].clipFrame
                                                                      - clip.startFrame) / duration
                                                    if (fraction < 0 || fraction > 1)
                                                        continue
                                                    const x = fraction * width
                                                    ctx.beginPath()
                                                    ctx.moveTo(x + 0.5, 0)
                                                    ctx.lineTo(x + 0.5, height)
                                                    ctx.stroke()
                                                }
                                            }
                                            Connections {
                                                target: App
                                                function onBeatsChanged() { beatCanvas.requestPaint() }
                                                function onCreativeChanged() {
                                                    beatCanvas.requestPaint()
                                                }
                                            }
                                        }

                                        // Compact creative badges.
                                        Row {
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.margins: 4
                                            spacing: 3
                                            visible: clip.effectCount > 0 || clip.hasText
                                                     || clip.hasMask || clip.speedCurve

                                            Rectangle {
                                                visible: clip.effectCount > 0
                                                width: effectBadge.implicitWidth + 8
                                                height: 14
                                                radius: 4
                                                color: Qt.alpha(Theme.accent, 0.55)
                                                Text {
                                                    id: effectBadge
                                                    anchors.centerIn: parent
                                                    text: I18n.t("fx ") + clip.effectCount
                                                    color: Theme.textPrimary
                                                    font.family: Theme.monoFamily
                                                    font.pixelSize: 9
                                                }
                                            }

                                            Rectangle {
                                                visible: clip.hasText
                                                width: 16
                                                height: 14
                                                radius: 4
                                                color: Qt.alpha(Theme.info, 0.6)
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: I18n.t("T")
                                                    color: Theme.textPrimary
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 9
                                                    font.weight: Font.Bold
                                                }
                                            }

                                            Rectangle {
                                                visible: clip.hasMask
                                                width: 16
                                                height: 14
                                                radius: 4
                                                color: Qt.alpha(Theme.warning, 0.6)
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: I18n.t("M")
                                                    color: Theme.textPrimary
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 9
                                                    font.weight: Font.Bold
                                                }
                                            }

                                            Rectangle {
                                                visible: clip.speedCurve
                                                width: 16
                                                height: 14
                                                radius: 4
                                                color: Qt.alpha(Theme.success, 0.6)
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: I18n.t("S")
                                                    color: Theme.textPrimary
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 9
                                                    font.weight: Font.Bold
                                                }
                                            }
                                        }

                                        Item {
                                            anchors.fill: parent
                                            anchors.margins: 2
                                            clip: true
                                            visible: clip.mediaType !== "audio"

                                            // A sharp filmstrip: the cached frame is
                                            // tiled horizontally at its natural aspect
                                            // instead of being stretched across the whole
                                            // clip, which was the source of the old blur.
                                            Image {
                                                anchors.fill: parent
                                                source: {
                                                    App.mediaCacheRevision
                                                    return App.thumbnailUrl(clip.assetId)
                                                }
                                                fillMode: Image.TileHorizontally
                                                horizontalAlignment: Image.AlignLeft
                                                verticalAlignment: Image.AlignVCenter
                                                sourceSize.width: Math.max(2, Math.round(height * 1.6))
                                                sourceSize.height: Math.max(2, Math.round(height))
                                                asynchronous: true
                                                cache: true
                                                opacity: 0.72
                                                visible: status === Image.Ready
                                            }

                                            Rectangle {
                                                anchors.fill: parent
                                                gradient: Gradient {
                                                    GradientStop { position: 0.0; color: Qt.alpha(Theme.surface, 0.02) }
                                                    GradientStop { position: 1.0; color: Qt.alpha(Theme.surface, 0.58) }
                                                }
                                            }
                                        }

                                        Canvas {
                                            anchors.fill: parent
                                            anchors.topMargin: 19
                                            anchors.bottomMargin: 4
                                            visible: clip.mediaType === "audio"
                                            property var peaks: {
                                                App.mediaCacheRevision
                                                return clip.mediaType === "audio"
                                                       ? App.waveformPeaks(clip.assetId) : []
                                            }
                                            onPeaksChanged: requestPaint()
                                            onWidthChanged: requestPaint()
                                            onHeightChanged: requestPaint()
                                            onPaint: {
                                                const ctx = getContext("2d")
                                                ctx.clearRect(0, 0, width, height)
                                                if (!peaks || peaks.length === 0 || width <= 0 || height <= 0)
                                                    return
                                                const mid = height / 2
                                                let maxPeak = 0.0001
                                                for (let i = 0; i < peaks.length; ++i)
                                                    maxPeak = Math.max(maxPeak, peaks[i])
                                                ctx.strokeStyle = Qt.rgba(0.36, 0.83, 0.62, 0.85)
                                                ctx.lineWidth = 1
                                                ctx.beginPath()
                                                for (let x = 0; x < width; x += 1) {
                                                    const index = Math.min(peaks.length - 1,
                                                                           Math.floor(x / width * peaks.length))
                                                    const amplitude = Math.max(0.02, peaks[index] / maxPeak) * mid * 0.95
                                                    ctx.moveTo(x + 0.5, mid - amplitude)
                                                    ctx.lineTo(x + 0.5, mid + amplitude)
                                                }
                                                ctx.stroke()
                                            }
                                        }

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            height: Math.min(parent.height, 19)
                                            color: Qt.alpha(Theme.bgDeep, 0.62)
                                            radius: Theme.radiusSm

                                            Row {
                                                anchors.fill: parent
                                                anchors.leftMargin: 5
                                                anchors.rightMargin: 4
                                                spacing: 4

                                                Text {
                                                    width: Math.max(0, parent.width - (clip.missing ? 58 : 38))
                                                    text: clip.name
                                                    color: Theme.textPrimary
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: Theme.fontMicro
                                                    font.weight: Font.Medium
                                                    elide: Text.ElideRight
                                                    verticalAlignment: Text.AlignVCenter
                                                    height: parent.height
                                                    textFormat: Text.PlainText
                                                }

                                                Text {
                                                    visible: clip.missing
                                                    text: I18n.t("MISSING")
                                                    color: Theme.danger
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 8
                                                    font.weight: Font.Bold
                                                    font.letterSpacing: 0.8
                                                    verticalAlignment: Text.AlignVCenter
                                                    height: parent.height
                                                }

                                                Text {
                                                    visible: !clip.enabled
                                                    text: I18n.t("OFF")
                                                    color: Theme.warning
                                                    font.family: Theme.monoFamily
                                                    font.pixelSize: 8
                                                    font.weight: Font.Bold
                                                    verticalAlignment: Text.AlignVCenter
                                                    height: parent.height
                                                }

                                                Text {
                                                    visible: !clip.missing && Math.abs(clip.speed - 1.0) > 0.001
                                                    text: clip.speed.toFixed(2) + "×"
                                                    color: Theme.textSecondary
                                                    font.family: Theme.monoFamily
                                                    font.pixelSize: 8
                                                    verticalAlignment: Text.AlignVCenter
                                                    height: parent.height
                                                }
                                            }
                                        }

                                        MouseArea {
                                            id: moveArea
                                            anchors.fill: parent
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                                            cursorShape: Qt.OpenHandCursor
                                            preventStealing: true

                                            onPressed: function(mouse) {
                                                if (mouse.button === Qt.RightButton) {
                                                    clip.dragging = false
                                                    return
                                                }
                                                // Store the press in the lane's
                                                // coordinate space. Using the
                                                // delegate-local x makes the delta
                                                // feed back into the clip position
                                                // while it moves, which teleports
                                                // clips when dragging right to left.
                                                const point = clip.mapToItem(lanesContent, mouse.x, mouse.y)
                                                clip.pressX = point.x
                                                clip.pressY = point.y
                                                clip.originStart = clip.startFrame
                                                clip.originEnd = clip.endFrame
                                                clip.dragDeltaFrames = 0
                                                clip.dragTrackOffset = 0
                                                clip.trimStartFrame = -1
                                                clip.trimEndFrame = -1
                                                clip.dragging = false
                                                clip.moveIds = clip.selected ? root.selectedClipIds.slice() : [clip.clipId]
                                                root.requestSelection(clip.clipId, mouse.modifiers & Qt.ControlModifier)
                                            }

                                            onPositionChanged: function(mouse) {
                                                if (!pressed || lane.locked)
                                                    return
                                                if (!(mouse.buttons & Qt.LeftButton))
                                                    return
                                                const point = clip.mapToItem(lanesContent, mouse.x, mouse.y)
                                                const dx = point.x - clip.pressX
                                                if (Math.abs(dx) > 3)
                                                    clip.dragging = true
                                                if (!clip.dragging)
                                                    return

                                                let target = clip.originStart + Math.round(dx / root.pxPerFrame)
                                                target = Math.max(0, target)
                                                const snapped = root.timeline.snapFrame(target,
                                                                                        Math.max(1, Math.round(8 / root.pxPerFrame)),
                                                                                        clip.moveIds)
                                                clip.dragDeltaFrames = snapped - clip.originStart

                                                const row = Math.floor((point.y - Theme.rulerHeight) / Theme.trackRowHeight)
                                                if (row >= 0 && row < root.timeline.trackCount) {
                                                    const targetId = root.timeline.trackIdAt(row)
                                                    const targetKind = root.timeline.trackKindAt(row)
                                                    const compatible = clip.mediaType === "audio"
                                                                       ? targetKind === "audio"
                                                                       : targetKind === "video"
                                                    const targetIndex = root.timeline.trackIndexForId(targetId)
                                                    const sourceIndex = root.timeline.trackIndexForId(root.timeline.trackIdForClip(clip.clipId))
                                                    if (compatible) {
                                                        clip.dragTrackOffset = targetIndex - sourceIndex
                                                    }
                                                }
                                            }

                                            onReleased: function(mouse) {
                                                if (clip.dragging) {
                                                    const originTrack = root.timeline.trackIdForClip(clip.clipId)
                                                    const originIndex = root.timeline.trackIndexForId(originTrack)
                                                    const targetIndex = originIndex + clip.dragTrackOffset
                                                    const targetId = targetIndex >= 0 && targetIndex < root.timeline.trackCount
                                                                     ? root.timeline.trackIdAt(targetIndex) : originTrack
                                                    const delta = clip.dragDeltaFrames
                                                    clip.dragDeltaFrames = 0
                                                    clip.dragTrackOffset = 0
                                                    clip.dragging = false
                                                    root.commitMove(clip.clipId, originTrack, targetId, delta, clip.moveIds)
                                                } else {
                                                    clip.dragging = false
                                                }
                                            }

                                            onClicked: function(mouse) {
                                                if (mouse.button === Qt.RightButton) {
                                                    root.requestSelection(clip.clipId, false)
                                                    const point = clip.mapToItem(root, mouse.x, mouse.y)
                                                    root.openClipMenu(clip.clipId, point)
                                                }
                                            }

                                            onDoubleClicked: {
                                                App.playback.seek(clip.startFrame)
                                            }
                                        }

                                        Rectangle {
                                            visible: clip.selected && !lane.locked
                                            x: 0
                                            width: 6
                                            height: parent.height
                                            color: Theme.accentHover
                                            opacity: leftTrimArea.pressed ? 1.0 : 0.7
                                            z: 5

                                            MouseArea {
                                                id: leftTrimArea
                                                anchors.fill: parent
                                                cursorShape: Qt.SizeHorCursor
                                                preventStealing: true

                                                onPressed: function(mouse) {
                                                    clip.originStart = clip.startFrame
                                                    clip.originEnd = clip.endFrame
                                                    clip.pressX = clip.mapToItem(lanesContent, mouse.x, 0).x
                                                    clip.trimStartFrame = clip.startFrame
                                                    clip.trimEndFrame = -1
                                                }
                                                onPositionChanged: function(mouse) {
                                                    if (!pressed)
                                                        return
                                                    const dx = clip.mapToItem(lanesContent, mouse.x, 0).x - clip.pressX
                                                    let frame = clip.originStart + Math.round(dx / root.pxPerFrame)
                                                    frame = Math.max(0, Math.min(clip.originEnd - 1, frame))
                                                    frame = root.timeline.snapFrame(frame,
                                                        Math.max(1, Math.round(8 / root.pxPerFrame)),
                                                        [clip.clipId])
                                                    clip.trimStartFrame = Math.max(0, Math.min(clip.originEnd - 1, frame))
                                                }
                                                onReleased: {
                                                    if (clip.trimStartFrame >= 0 && clip.trimStartFrame !== clip.startFrame)
                                                        root.timeline.trimClipStart(clip.clipId, clip.trimStartFrame)
                                                    clip.trimStartFrame = -1
                                                }
                                            }
                                        }

                                        Rectangle {
                                            visible: clip.selected && !lane.locked
                                            x: parent.width - 6
                                            width: 6
                                            height: parent.height
                                            color: Theme.accentHover
                                            opacity: rightTrimArea.pressed ? 1.0 : 0.7
                                            z: 5

                                            MouseArea {
                                                id: rightTrimArea
                                                anchors.fill: parent
                                                cursorShape: Qt.SizeHorCursor
                                                preventStealing: true

                                                onPressed: function(mouse) {
                                                    clip.originStart = clip.startFrame
                                                    clip.originEnd = clip.endFrame
                                                    clip.pressX = clip.mapToItem(lanesContent, mouse.x, 0).x
                                                    clip.trimEndFrame = clip.endFrame
                                                    clip.trimStartFrame = -1
                                                }
                                                onPositionChanged: function(mouse) {
                                                    if (!pressed)
                                                        return
                                                    const dx = clip.mapToItem(lanesContent, mouse.x, 0).x - clip.pressX
                                                    let frame = clip.originEnd + Math.round(dx / root.pxPerFrame)
                                                    frame = Math.max(clip.originStart + 1, frame)
                                                    frame = root.timeline.snapFrame(frame,
                                                        Math.max(1, Math.round(8 / root.pxPerFrame)),
                                                        [clip.clipId])
                                                    clip.trimEndFrame = Math.max(clip.originStart + 1, frame)
                                                }
                                                onReleased: {
                                                    if (clip.trimEndFrame >= 0 && clip.trimEndFrame !== clip.endFrame)
                                                        root.timeline.trimClipEnd(clip.clipId, clip.trimEndFrame)
                                                    clip.trimEndFrame = -1
                                                }
                                            }
                                        }

                                        ToolTip.visible: moveArea.containsMouse && !clip.dragging
                                        ToolTip.text: clip.name + "\n" + root.timeline.timecode(clip.startFrame)
                                                        + " → " + root.timeline.timecode(clip.endFrame)
                                                        + " · " + clip.durationFrames + " frames"
                                        ToolTip.delay: 800

                                        // Clip-level drop target: dragging a
                                        // text style, effect, transition or
                                        // template from the library onto a clip
                                        // applies it to that exact clip.
                                        DropArea {
                                            anchors.fill: parent
                                            keys: ["text/plain"]
                                            z: 40

                                            onEntered: function(drag) {
                                                const text = drag.getDataAsString("text/plain")
                                                if (text && (text.indexOf("veyra-effect:") === 0
                                                             || text.indexOf("veyra-transition:") === 0
                                                             || text.indexOf("veyra-text:") === 0
                                                             || text.indexOf("veyra-template:") === 0
                                                             || text.indexOf("veyra-asset:") === 0))
                                                    drag.acceptProposedAction()
                                            }

                                            onDropped: function(drop) {
                                                const text = drop.getDataAsString("text/plain")
                                                if (root.handleClipDrop(clip.clipId, text))
                                                    return
                                                if (text && text.indexOf("veyra-asset:") === 0) {
                                                    const assetId = text.substring("veyra-asset:".length)
                                                    let frame = root.frameAtX(clip.x + drop.x)
                                                    frame = root.timeline.snapFrame(frame,
                                                        Math.max(1, Math.round(8 / root.pxPerFrame)))
                                                    const result = App.addClipAt(assetId, lane.trackId, frame)
                                                    if (!result.ok)
                                                        App.showToast(result.error
                                                                      || "The clip could not be added.",
                                                                      "warning")
                                                    else
                                                        root.selectionChanged([result.clipId])
                                                }
                                            }
                                        }
                                    }
                                }

                                DropArea {
                                    anchors.fill: parent
                                    keys: ["text/plain"]

                                    onEntered: function(drag) {
                                        drag.acceptProposedAction()
                                    }

                                    onDropped: function(drop) {
                                        const text = drop.getDataAsString("text/plain")
                                        if (!text || text.indexOf("veyra-asset:") !== 0)
                                            return
                                        const assetId = text.substring("veyra-asset:".length)
                                        let frame = root.frameAtX(drop.x)
                                        frame = root.timeline.snapFrame(frame,
                                            Math.max(1, Math.round(8 / root.pxPerFrame)))
                                        const result = App.addClipAt(assetId, lane.trackId, frame)
                                        if (!result.ok)
                                            App.showToast(result.error || "The clip could not be added.",
                                                          "warning")
                                        else
                                            root.selectionChanged([result.clipId])
                                    }
                                }
                            }
                        }

                        Rectangle {
                            x: root.timeline ? root.timeline.playheadFrame * root.pxPerFrame : 0
                            y: 0
                            width: 1
                            height: lanesContent.height
                            color: Theme.playhead
                            z: 25
                        }

                        Rectangle {
                            x: root.timeline ? root.timeline.playheadFrame * root.pxPerFrame - 4 : -4
                            y: 0
                            width: 9
                            height: 12
                            radius: 2
                            color: Theme.playhead
                            z: 26
                        }

                        MouseArea {
                            x: 0
                            y: 0
                            width: lanesContent.width
                            height: Theme.rulerHeight
                            cursorShape: Qt.PointingHandCursor
                            onPressed: function(mouse) {
                                root.selectionChanged([])
                                if (root.timeline)
                                    root.timeline.playheadFrame = root.frameAtX(mouse.x)
                            }
                            onPositionChanged: function(mouse) {
                                if (pressed && root.timeline)
                                    root.timeline.playheadFrame = root.frameAtX(mouse.x)
                            }
                        }
                    }
                }
            }

            EmptyState {
                anchors.fill: parent
                anchors.leftMargin: Theme.trackHeaderWidth + 1
                anchors.topMargin: Theme.rulerHeight
                z: 10
                compact: true
                visible: root.timeline !== null && root.timeline.clipCount === 0
                icon: "timeline"
                title: I18n.t("Timeline is empty")
                body: I18n.t("Drag media from the bin onto a track, or use Insert at playhead. Video clips carry their audio automatically.")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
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
                anchors.leftMargin: Theme.space4
                anchors.rightMargin: Theme.space4
                spacing: Theme.space3

                Text {
                    text: root.selectedClipIds.length > 0
                          ? root.selectedClipIds.length + " "
                            + I18n.tp(root.selectedClipIds.length, "clip selected", "clips selected")
                          : I18n.t("Click the ruler to move the playhead")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                    textFormat: Text.PlainText
                }

                Item {
                    Layout.fillWidth: true
                }

                Text {
                    text: root.timeline ? I18n.t("Playhead") + " "
                                          + root.timeline.timecode(root.timeline.playheadFrame) : ""
                    color: Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    textFormat: Text.PlainText
                }
            }
        }
    }

    VMenu {
        id: addTrackMenu
        width: 208

        VMenuItem {
            text: I18n.t("Add video track")
            iconName: "video"
            onTriggered: if (root.timeline) root.timeline.addTrack("video")
        }

        VMenuItem {
            text: I18n.t("Add audio track")
            iconName: "audio"
            onTriggered: if (root.timeline) root.timeline.addTrack("audio")
        }
    }

    // ----------------------------------------------------------------------
    // Clip context menu. Every action targets root.contextClipId so the menu
    // can live outside the scrolling delegate.
    // ----------------------------------------------------------------------
    VMenu {
        id: clipMenu
        width: 250

        VMenuItem {
            text: I18n.t("Split at Playhead")
            iconName: "scissors"
            shortcutText: "S"
            enabled: root.contextClipId.length > 0
            onTriggered: {
                if (!root.timeline || root.contextClipId.length === 0)
                    return
                const created = root.timeline.splitClips([root.contextClipId],
                                                         root.timeline.playheadFrame)
                if (created.length > 0)
                    root.selectionChanged(created)
            }
        }

        VMenuItem {
            text: I18n.t("Duplicate")
            iconName: "copy"
            shortcutText: "Ctrl+D"
            enabled: root.contextClipId.length > 0
            onTriggered: {
                if (!root.timeline || root.contextClipId.length === 0)
                    return
                const created = root.timeline.duplicateClips([root.contextClipId])
                if (created.length > 0)
                    root.selectionChanged(created)
            }
        }

        VMenuSeparator {}

        VMenuItem {
            text: root.contextClipEnabled ? I18n.t("Disable clip") : I18n.t("Enable clip")
            iconName: "eye"
            enabled: root.contextClipId.length > 0
            onTriggered: root.toggleContextClip()
        }

        VMenuSeparator {}

        VMenuItem {
            id: effectMenuItem
            text: I18n.t("Add effect")
            iconName: "sparkles"
            enabled: root.contextClipId.length > 0
            onTriggered: root.openEffectMenu(effectMenuItem)
        }

        VMenuItem {
            id: transitionMenuItem
            text: I18n.t("Transition")
            iconName: "transitions"
            enabled: root.contextClipId.length > 0
            onTriggered: root.openTransitionMenu(transitionMenuItem)
        }

        VMenuItem {
            id: textMenuItem
            text: I18n.t("Add text")
            iconName: "text"
            enabled: root.contextClipId.length > 0
            onTriggered: root.openTextMenu(textMenuItem)
        }

        VMenuItem {
            id: volumeMenuItem
            text: I18n.t("Volume")
            iconName: "volume"
            shortcutText: root.contextClipVolume + "%"
            enabled: root.contextClipId.length > 0
            onTriggered: root.openVolumeMenu(volumeMenuItem)
        }

        VMenuItem {
            id: audioMenuItem
            text: I18n.t("Audio fade & cleanup")
            iconName: "audio"
            shortcutText: root.contextClipFadeIn > 0 || root.contextClipFadeOut > 0
                          || root.contextClipNoise > 0 ? I18n.t("On") : ""
            enabled: root.contextClipId.length > 0
            onTriggered: root.openAudioMenu(audioMenuItem)
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Delete")
            iconName: "trash"
            shortcutText: "Del"
            destructive: true
            enabled: root.contextClipId.length > 0
            onTriggered: {
                if (!root.timeline || root.contextClipId.length === 0)
                    return
                if (root.timeline.removeClips([root.contextClipId]))
                    root.selectionChanged([])
            }
        }

        VMenuItem {
            text: I18n.t("Ripple Delete")
            iconName: "trash"
            shortcutText: "Shift+Del"
            destructive: true
            enabled: root.contextClipId.length > 0
            onTriggered: {
                if (!root.timeline || root.contextClipId.length === 0)
                    return
                if (root.timeline.removeClipsRipple([root.contextClipId]))
                    root.selectionChanged([])
            }
        }
    }

    // Secondary menus for the clip context menu. They open beside the parent
    // item instead of relying on nested menus, which custom MenuItem types do
    // not always register as submenus.
    VMenu {
        id: effectMenu
        width: 220

        Repeater {
            model: root.quickEffectIds

            VMenuItem {
                text: I18n.t(root.effectLabel(modelData))
                onTriggered: root.addContextEffect(modelData)
            }
        }
    }

    VMenu {
        id: transitionMenu
        width: 220

        Repeater {
            model: [
                { "type": "fadeIn", "label": "Fade In" },
                { "type": "fadeOut", "label": "Fade Out" },
                { "type": "crossDissolve", "label": "Cross Dissolve" },
                { "type": "dipToBlack", "label": "Dip to Black" },
                { "type": "wipeLeft", "label": "Wipe Left" },
                { "type": "zoomIn", "label": "Zoom In" },
                { "type": "blurTransition", "label": "Blur Transition" }
            ]

            VMenuItem {
                text: I18n.t(modelData.label)
                onTriggered: root.applyContextTransition(
                                 modelData.type,
                                 modelData.type === "fadeOut" ? "out" : "in")
            }
        }
    }

    VMenu {
        id: textMenu
        width: 220

        VMenuItem {
            text: I18n.t("Simple Title")
            onTriggered: root.addContextPlainText()
        }

        Repeater {
            model: [
                { "id": "text.modernLowerThird", "label": "Modern Lower Third" },
                { "id": "text.subtitle", "label": "Subtitle" },
                { "id": "text.typewriter", "label": "Typewriter" },
                { "id": "text.cinematicTitle", "label": "Cinematic Title" },
                { "id": "text.boldCaption", "label": "Bold Caption" }
            ]

            VMenuItem {
                text: I18n.t(modelData.label)
                onTriggered: root.applyContextPreset(modelData.id)
            }
        }
    }

    VMenu {
        id: volumeMenu
        width: 190

        Repeater {
            model: [
                { "value": 0, "label": "Mute" },
                { "value": 50, "label": "50%" },
                { "value": 100, "label": "100%" },
                { "value": 150, "label": "150%" },
                { "value": 200, "label": "200%" }
            ]

            VMenuItem {
                text: modelData.value === 0 ? I18n.t(modelData.label) : modelData.label
                iconName: modelData.value === 0 ? "mute" : "volume"
                onTriggered: root.setContextVolume(modelData.value)
            }
        }
    }

    VMenu {
        id: audioMenu
        width: 230

        VMenuItem {
            text: I18n.t("Fade in 1 s")
            iconName: "audio"
            onTriggered: root.setContextFade(1, root.contextClipFadeOut)
        }

        VMenuItem {
            text: I18n.t("Fade out 1 s")
            iconName: "audio"
            onTriggered: root.setContextFade(root.contextClipFadeIn, 1)
        }

        VMenuItem {
            text: I18n.t("Fade in and out 1 s")
            iconName: "audio"
            onTriggered: root.setContextFade(1, 1)
        }

        VMenuItem {
            text: I18n.t("Remove fades")
            iconName: "close"
            enabled: root.contextClipFadeIn > 0 || root.contextClipFadeOut > 0
            onTriggered: root.setContextFade(0, 0)
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Noise reduction")
            iconName: "effects"
            shortcutText: root.contextClipNoise > 0.01 ? Math.round(root.contextClipNoise * 100) + "%"
                                                      : I18n.t("Off")
            onTriggered: root.toggleContextNoise()
        }
    }
}
