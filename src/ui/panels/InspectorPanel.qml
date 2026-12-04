import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Rectangle {
    id: root

    property string selectedMediaId: ""
    property string selectedClipId: ""
    property string relinkAssetId: ""

    signal projectSettingsRequested()
    signal mediaRemoved(string assetId)
    signal clipRemoved(string clipId)
    signal selectionRequested(var clipIds)

    readonly property var emptyAsset: ({
        id: "", name: "", typeKey: "", typeLabel: "Project", durationLabel: "—",
        resolutionLabel: "—", frameRate: 0, frameRateLabel: "—", videoCodec: "",
        audioLabel: "—", fileSizeLabel: "—", addedAt: "", folderPath: "",
        probeError: "", filePath: "", fileExists: true, metadataReady: true
    })
    readonly property var asset: {
        if (!selectedMediaId)
            return emptyAsset
        const details = App.mediaDetails(selectedMediaId)
        return details && details.id !== undefined ? details : emptyAsset
    }
    readonly property bool hasAsset: asset && asset.id !== undefined && asset.id.length > 0

    readonly property var clipInfo: {
        if (!selectedClipId || !App.timelineModel)
            return ({})
        App.timelineModel.revision
        return App.timelineModel.clipInfo(selectedClipId)
    }
    readonly property bool hasClip: clipInfo && clipInfo.clipId !== undefined && clipInfo.clipId.length > 0
    readonly property int speedIndex: {
        if (!hasClip)
            return 2
        const speeds = [0.25, 0.5, 1.0, 1.5, 2.0, 4.0]
        let best = 0
        for (let i = 0; i < speeds.length; ++i) {
            if (Math.abs(speeds[i] - clipInfo.speed) < Math.abs(speeds[best] - clipInfo.speed))
                best = i
        }
        return best
    }
    readonly property var catalog: {
        root.creativeTick
        return App.creativeCatalog()
    }
    readonly property var creative: root.hasClip ? (root.clipInfo.creative || ({})) : ({})
    readonly property var effectInstances: root.creative.effects || []
    readonly property var animationChannels: root.creative.animations || ({})
    property int creativeTick: 0
    property string effectSearch: ""
    property int effectCategoryIndex: 0
    property string copiedEffectJson: ""
    property string activeChannel: "transform.opacity"
    property real selectedKeyFrame: -1
    property real beatSensitivity: 0.5

    readonly property var effectCategories: {
        const out = ["All"]
        const list = root.catalog.effects || []
        for (let i = 0; i < list.length; ++i) {
            if (out.indexOf(list[i].category) < 0)
                out.push(list[i].category)
        }
        return out
    }

    function effectFilteredIds() {
        const out = []
        const list = root.catalog.effects || []
        const category = effectCategories[Math.max(0, root.effectCategoryIndex)]
        const needle = root.effectSearch.trim().toLowerCase()
        for (let i = 0; i < list.length; ++i) {
            if (category !== "All" && list[i].category !== category)
                continue
            if (needle.length > 0
                    && list[i].name.toLowerCase().indexOf(needle) < 0
                    && list[i].description.toLowerCase().indexOf(needle) < 0)
                continue
            out.push(list[i].id)
        }
        return out
    }

    function effectLabel(effectId) {
        const definition = effectDefinition(effectId)
        return definition ? definition.name : effectId
    }

    function addFilteredEffect(index) {
        const ids = effectFilteredIds()
        if (index >= 0 && index < ids.length && root.hasClip)
            App.addCreativeEffect(root.clipInfo.clipId, ids[index])
    }

    function currentChannelKeys() {
        const channel = root.animationChannels[root.activeChannel]
        return channel && channel.keys ? channel.keys : []
    }

    function currentChannelValue() {
        const channel = root.animationChannels[root.activeChannel]
        return channel ? channel.defaultValue : 1.0
    }

    function effectDefinition(effectId) {
        const list = root.catalog.effects || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === effectId)
                return list[i]
        }
        return null
    }

    function parameterValue(instance, parameter) {
        if (instance && instance.parameters && instance.parameters[parameter.id] !== undefined)
            return instance.parameters[parameter.id]
        if (parameter.type === "bool")
            return parameter.defaultValue > 0.5
        if (parameter.type === "color")
            return parameter.defaultText
        if (parameter.type === "enum" || parameter.type === "text")
            return parameter.defaultText
        return parameter.defaultValue
    }

    function transitionValues() {
        const list = root.catalog.transitions || []
        const values = ["None"]
        for (let i = 0; i < list.length; ++i)
            values.push(list[i].label)
        return values
    }

    function transitionIdAt(index) {
        if (index <= 0)
            return ""
        const list = root.catalog.transitions || []
        return index - 1 < list.length ? list[index - 1].id : ""
    }

    readonly property var effectNames: {
        const out = []
        const list = root.catalog.effects || []
        for (let i = 0; i < list.length; ++i)
            out.push(list[i].name)
        return out
    }

    function effectIdAt(index) {
        const list = root.catalog.effects || []
        return index >= 0 && index < list.length ? list[index].id : ""
    }

    readonly property var presetItems: root.catalog.presets || []
    property int presetCategoryIndex: 0
    property string presetName: ""

    function presetCategories() {
        const out = ["All"]
        for (let i = 0; i < root.presetItems.length; ++i) {
            if (out.indexOf(root.presetItems[i].category) < 0)
                out.push(root.presetItems[i].category)
        }
        return out
    }

    function filteredPresets() {
        const out = []
        const category = presetCategories()[Math.max(0, root.presetCategoryIndex)]
        for (let i = 0; i < root.presetItems.length; ++i) {
            if (category === "All" || root.presetItems[i].category === category)
                out.push(root.presetItems[i])
        }
        return out
    }

    function textPresets() {
        const out = []
        for (let i = 0; i < root.presetItems.length; ++i) {
            const category = root.presetItems[i].category
            if (category === "text" || category === "text-animation")
                out.push(root.presetItems[i])
        }
        return out
    }

    function speedPresetNames() {
        const out = ["Constant"]
        const list = root.catalog.speedPresets || []
        for (let i = 0; i < list.length; ++i)
            out.push(list[i].label)
        return out
    }

    function speedPresetIdAt(index) {
        if (index <= 0)
            return ""
        const list = root.catalog.speedPresets || []
        return index - 1 < list.length ? list[index - 1].id : ""
    }

    function keyframeChannels() {
        return ["transform.scaleX", "transform.scaleY", "transform.positionX",
                "transform.positionY", "transform.rotation", "transform.opacity",
                "text.opacity", "text.scaleX", "text.positionX", "text.positionY",
                "text.rotation", "text.letterSpacing", "text.fontSize", "text.blur",
                "text.reveal", "mask.opacity", "mask.feather", "mask.x", "mask.y",
                "mask.width", "mask.height", "mask.rotation"]
    }

    function transitionIndex(type) {
        const list = root.catalog.transitions || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === type)
                return i + 1
        }
        return 0
    }

    function shapeIndex(shape) {
        const shapes = root.catalog.maskShapes || []
        const index = shapes.indexOf(shape)
        return index >= 0 ? index : 0
    }

    function shapeAt(index) {
        const shapes = root.catalog.maskShapes || ["rectangle"]
        return index >= 0 && index < shapes.length ? shapes[index] : "rectangle"
    }

    function updateText(patch) {
        if (!root.hasClip)
            return
        const layer = root.creative.text || ({})
        for (const key in patch)
            layer[key] = patch[key]
        App.setClipText(root.clipInfo.clipId, layer)
    }

    function updateMask(patch) {
        if (!root.hasClip)
            return
        const mask = root.creative.mask || ({})
        for (const key in patch)
            mask[key] = patch[key]
        App.setClipMask(root.clipInfo.clipId, mask)
    }

    function updateTransform(patch) {
        if (!root.hasClip)
            return
        const transform = root.creative.transform || ({})
        for (const key in patch)
            transform[key] = patch[key]
        App.setClipTransform(root.clipInfo.clipId, transform)
    }

    function channelKeys(channel) {
        const animation = root.animationChannels[channel]
        return animation && animation.keys ? animation.keys : []
    }

    function selectedKey() {
        const keys = root.channelKeys(root.activeChannel)
        for (let i = 0; i < keys.length; ++i) {
            if (Math.abs(keys[i].frame - root.selectedKeyFrame) < 0.01)
                return keys[i]
        }
        return null
    }

    function selectNearestKey(frame) {
        const keys = root.channelKeys(root.activeChannel)
        let best = null
        let bestDistance = 1e9
        for (let i = 0; i < keys.length; ++i) {
            const distance = Math.abs(keys[i].frame - frame)
            if (distance < bestDistance) {
                bestDistance = distance
                best = keys[i]
            }
        }
        root.selectedKeyFrame = best ? best.frame : -1
        return best
    }

    function seekToLocalFrame(frame) {
        if (!root.hasClip)
            return
        App.timelineModel.playheadFrame = Math.max(0, Math.round(root.clipInfo.startFrame + frame))
    }

    readonly property var beatData: {
        root.creativeTick
        return root.hasClip ? App.clipBeats(root.clipInfo.clipId) : ({})
    }

    function scrollToSection(index) {
        const targets = [timingSection, speedSection, effectsSection, transformSection,
                         textSection, maskSection, beatsSection, keyframesSection]
        const target = targets[index]
        if (!target)
            return
        clipFlick.contentY = Math.max(0, Math.min(clipFlick.contentHeight - clipFlick.height,
                                                  target.y - Theme.space2))
    }

    function seekBeat(direction) {
        if (!root.hasClip)
            return
        const markers = root.beatData.markers || []
        let best = null
        const playhead = App.timelineModel.playheadFrame
        for (let i = 0; i < markers.length; ++i) {
            const frame = markers[i].clipFrame
            if (direction < 0 && frame < playhead - 0.5
                    && (!best || frame > best.clipFrame))
                best = markers[i]
            if (direction > 0 && frame > playhead + 0.5
                    && (!best || frame < best.clipFrame))
                best = markers[i]
        }
        if (best)
            App.timelineModel.playheadFrame = best.clipFrame
    }

    radius: Theme.radiusLg
    color: Theme.surface
    border.width: 1
    border.color: Theme.border
    clip: true

    function typeIcon(type) {
        switch (type) {
        case "video": return "video"
        case "audio": return "audio"
        case "image": return "image"
        default: return "file"
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            title: I18n.t("Inspector")
            Layout.fillWidth: true

            Badge {
                text: root.hasAsset ? root.asset.typeLabel : I18n.t("Project")
                tone: root.hasAsset ? "accent" : "neutral"
            }
        }

        // Quick section navigation, inspired by Concat's inspector tabs.
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            visible: root.hasClip

            Flickable {
                anchors.fill: parent
                anchors.leftMargin: Theme.space2
                anchors.rightMargin: Theme.space2
                contentWidth: sectionRow.width
                contentHeight: height
                clip: true
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds

                Row {
                    id: sectionRow
                    height: parent.height
                    spacing: Theme.space1

                    Repeater {
                        model: [I18n.t("Timing"), I18n.t("Speed"), I18n.t("Effects"),
                                I18n.t("Transform"), I18n.t("Text"), I18n.t("Mask"),
                                I18n.t("Beats"), I18n.t("Keys")]

                        Rectangle {
                            id: sectionChip
                            required property int index
                            required property string modelData

                            width: sectionChipText.implicitWidth + Theme.space3
                            height: 26
                            y: 5
                            radius: Theme.radiusPill
                            color: sectionChipMouse.containsMouse ? Theme.surfaceHover
                                                                  : Theme.surfaceAlt
                            border.width: 1
                            border.color: Theme.border

                            Text {
                                id: sectionChipText
                                anchors.centerIn: parent
                                text: sectionChip.modelData
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontMicro
                                font.weight: Font.Medium
                            }

                            MouseArea {
                                id: sectionChipMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.scrollToSection(sectionChip.index)
                            }
                        }
                    }
                }
            }
        }

        Flickable {
            id: clipFlick
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.hasClip
            contentWidth: width
            contentHeight: clipContent.implicitHeight + Theme.space6 * 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: VScrollBar {
                policy: ScrollBar.AsNeeded
            }

            ColumnLayout {
                id: clipContent
                x: Theme.space4
                y: Theme.space4
                width: parent.width - Theme.space8
                spacing: Theme.space4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space3

                    Rectangle {
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        radius: Theme.radiusMd
                        color: Theme.accentFaint
                        border.width: 1
                        border.color: Theme.accentBorder

                        Icon {
                            anchors.centerIn: parent
                            name: root.clipInfo.mediaType === "audio" ? "audio"
                                  : root.clipInfo.mediaType === "image" ? "image" : "video"
                            size: 20
                            iconOpacity: 0.85
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            Layout.fillWidth: true
                            text: root.hasClip ? root.clipInfo.name : ""
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSubtitle
                            font.weight: Font.DemiBold
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            maximumLineCount: 2
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                        }

                        Row {
                            spacing: Theme.space1

                            Badge {
                                text: root.hasClip ? root.clipInfo.trackName : "Clip"
                                tone: "accent"
                            }

                            Badge {
                                visible: root.hasClip && root.clipInfo.trackLocked
                                text: I18n.t("Locked")
                                tone: "warning"
                            }

                            Badge {
                                visible: root.hasClip && root.clipInfo.missing
                                text: I18n.t("Missing")
                                tone: "danger"
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    visible: root.hasClip && root.clipInfo.missing
                    implicitHeight: clipMissingLayout.implicitHeight + Theme.space4
                    radius: Theme.radiusSm
                    color: Theme.dangerSoft
                    border.width: 1
                    border.color: Theme.dangerBorder

                    RowLayout {
                        id: clipMissingLayout
                        anchors.fill: parent
                        anchors.margins: Theme.space2 + 2
                        spacing: Theme.space2

                        Icon {
                            name: "alert"
                            size: 16
                            Layout.alignment: Qt.AlignTop
                        }

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("The source file for this clip is missing. Relink it to restore playback.")
                            color: Theme.danger
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider
                }

                SectionLabel {
                    id: timingSection
                    text: I18n.t("Clip timing")
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Track")
                        value: root.hasClip ? root.clipInfo.trackName : ""
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Starts")
                        value: root.hasClip ? root.clipInfo.startTimecode : ""
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Duration")
                        value: root.hasClip ? root.clipInfo.durationTimecode + "  ·  "
                                             + root.clipInfo.durationSeconds.toFixed(2) + " s" : ""
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Source in")
                        value: root.hasClip ? (root.clipInfo.sourceInUs / 1000000).toFixed(2) + " s" : ""
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Source out")
                        value: root.hasClip ? (root.clipInfo.sourceOutUs / 1000000).toFixed(2) + " s" : ""
                        labelWidth: 78
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider
                }

                SectionLabel {
                    text: I18n.t("Audio")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Volume")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: volumeSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 200
                        stepSize: 1
                        value: root.hasClip ? root.clipInfo.volume * 100 : 100
                        onMoved: if (root.hasClip) volumeValue.text = Math.round(value) + "%"
                        onPressedChanged: {
                            if (!pressed && root.hasClip) {
                                App.timelineModel.setClipVolume(root.clipInfo.clipId, value / 100)
                                volumeSlider.value = root.clipInfo.volume * 100
                            }
                        }

                        background: Rectangle {
                            x: volumeSlider.leftPadding
                            y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                            width: volumeSlider.availableWidth
                            height: 3
                            radius: 2
                            color: Theme.surfaceActive

                            Rectangle {
                                width: volumeSlider.visualPosition * parent.width
                                height: parent.height
                                radius: parent.radius
                                color: Theme.accent
                            }
                        }

                        handle: Rectangle {
                            x: volumeSlider.leftPadding + volumeSlider.visualPosition
                               * (volumeSlider.availableWidth - width)
                            y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                            width: 12
                            height: 12
                            radius: 6
                            color: Theme.textPrimary
                            border.width: 2
                            border.color: Theme.accent
                        }
                    }

                    Text {
                        id: volumeValue
                        Layout.preferredWidth: 38
                        text: root.hasClip ? Math.round(root.clipInfo.volume * 100) + "%" : "100%"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Fade in")
                        Layout.preferredWidth: 74
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VSlider {
                        id: fadeInSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 5
                        stepSize: 0.1
                        value: root.hasClip ? root.clipInfo.fadeInSeconds : 0
                        onMoved: fadeInValue.text = value.toFixed(1) + " s"
                        onPressedChanged: {
                            if (pressed || !root.hasClip)
                                return
                            App.timelineModel.setClipFade(root.clipInfo.clipId, value,
                                                          root.clipInfo.fadeOutSeconds)
                        }
                    }

                    Text {
                        id: fadeInValue
                        Layout.preferredWidth: 42
                        text: root.hasClip ? root.clipInfo.fadeInSeconds.toFixed(1) + " s" : "0.0 s"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Fade out")
                        Layout.preferredWidth: 74
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VSlider {
                        id: fadeOutSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 5
                        stepSize: 0.1
                        value: root.hasClip ? root.clipInfo.fadeOutSeconds : 0
                        onMoved: fadeOutValue.text = value.toFixed(1) + " s"
                        onPressedChanged: {
                            if (pressed || !root.hasClip)
                                return
                            App.timelineModel.setClipFade(root.clipInfo.clipId,
                                                          root.clipInfo.fadeInSeconds, value)
                        }
                    }

                    Text {
                        id: fadeOutValue
                        Layout.preferredWidth: 42
                        text: root.hasClip ? root.clipInfo.fadeOutSeconds.toFixed(1) + " s" : "0.0 s"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Noise reduction")
                        Layout.preferredWidth: 100
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VSlider {
                        id: noiseSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 100
                        stepSize: 1
                        value: root.hasClip ? root.clipInfo.noiseReduction * 100 : 0
                        onMoved: noiseValue.text = Math.round(value) + "%"
                        onPressedChanged: {
                            if (pressed || !root.hasClip)
                                return
                            App.timelineModel.setClipNoiseReduction(root.clipInfo.clipId,
                                                                    value / 100)
                        }
                    }

                    Text {
                        id: noiseValue
                        Layout.preferredWidth: 38
                        text: root.hasClip ? Math.round(root.clipInfo.noiseReduction * 100) + "%"
                                          : "0%"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: I18n.t("Fade and noise reduction are applied live and in the exported file.")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                    wrapMode: Text.WordWrap
                }

                SectionLabel {
                    id: speedSection
                    text: I18n.t("Playback speed")
                }

                VComboBox {
                    Layout.fillWidth: true
                    model: ["0.25×", "0.5×", "1×", "1.5×", "2×", "4×"]
                    currentIndex: root.speedIndex
                    onActivated: if (root.hasClip)
                                     App.timelineModel.setClipSpeed(root.clipInfo.clipId,
                                                                    [0.25, 0.5, 1.0, 1.5, 2.0, 4.0][currentIndex])
                }

                Text {
                    Layout.fillWidth: true
                    text: I18n.t("Speed changes retime the clip using its source time. Velocity curves are evaluated on the CPU and share the same definition with export.")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider
                }

                SectionLabel {
                    text: I18n.t("Creative presets")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VComboBox {
                        id: presetCategoryCombo
                        Layout.preferredWidth: 120
                        model: root.presetCategories()
                        currentIndex: root.presetCategoryIndex
                        onActivated: root.presetCategoryIndex = currentIndex
                    }

                    VComboBox {
                        id: presetCombo
                        Layout.fillWidth: true
                        model: {
                            const list = root.filteredPresets()
                            const out = []
                            for (let i = 0; i < list.length; ++i)
                                out.push(list[i].name)
                            return out
                        }
                    }

                    VButton {
                        compact: true
                        text: I18n.t("Apply")
                        enabled: root.hasClip && presetCombo.currentIndex >= 0
                                 && presetCombo.currentIndex < root.filteredPresets().length
                        onClicked: {
                            const preset = root.filteredPresets()[presetCombo.currentIndex]
                            if (preset)
                                App.applyCreativePreset(root.clipInfo.clipId, preset.id)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VTextField {
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Save current look as preset…")
                        text: root.presetName
                        onTextChanged: root.presetName = text
                    }

                    VButton {
                        compact: true
                        text: I18n.t("Save")
                        enabled: root.hasClip && root.presetName.trim().length > 0
                        onClicked: {
                            const result = App.saveCreativePreset(
                                             root.presetName, "user",
                                             root.creative)
                            if (!result.ok)
                                App.showToast(result.error || "The preset could not be saved.",
                                              "error")
                            else
                                root.presetName = ""
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Export")
                        enabled: presetCombo.currentIndex >= 0
                                 && presetCombo.currentIndex < root.filteredPresets().length
                        onClicked: {
                            const preset = root.filteredPresets()[presetCombo.currentIndex]
                            if (preset) {
                                exportPresetDialog.currentPresetId = preset.id
                                exportPresetDialog.open()
                            }
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Import")
                        onClicked: importPresetDialog.open()
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        variant: "danger"
                        text: I18n.t("Delete")
                        enabled: {
                            const list = root.filteredPresets()
                            if (presetCombo.currentIndex < 0
                                    || presetCombo.currentIndex >= list.length)
                                return false
                            return !list[presetCombo.currentIndex].builtIn
                        }
                        onClicked: {
                            const preset = root.filteredPresets()[presetCombo.currentIndex]
                            if (preset && App.deleteCreativePreset(preset.id))
                                App.showToast("Preset deleted.", "success")
                        }
                    }
                }

                SectionLabel {
                    text: I18n.t("Velocity")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VComboBox {
                        id: speedCombo
                        Layout.fillWidth: true
                        model: root.speedPresetNames()
                        currentIndex: 0
                        onActivated: if (root.hasClip)
                                         App.setClipSpeedCurve(root.clipInfo.clipId,
                                                               root.speedPresetIdAt(currentIndex),
                                                               root.clipInfo.speed,
                                                               reverseSwitch.checked)
                    }

                    VSwitch {
                        id: reverseSwitch
                        text: I18n.t("Reverse")
                        checked: root.creative.speed ? root.creative.speed.reverse : false
                        onToggled: {
                            if (!root.hasClip)
                                return
                            const points = root.creative.speed
                                    && root.creative.speed.points
                                    ? root.creative.speed.points : []
                            App.setClipSpeedCurvePoints(root.clipInfo.clipId, points, checked)
                        }
                    }
                }

                Canvas {
                    id: speedCurveCanvas
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    readonly property var points: {
                        root.creativeTick
                        root.creative
                        return speedCurveMouse.dragging
                                ? speedCurveMouse.dragPoints
                                : (root.creative.speed && root.creative.speed.points
                                   ? root.creative.speed.points : [])
                    }

                    function pointToPixel(point) {
                        return {
                            x: Math.max(0, Math.min(width, point.time * width)),
                            y: Math.max(0, Math.min(height,
                                1.0 - (point.speed - 0.05) / 7.95) * height)
                        }
                    }

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.fillStyle = Qt.rgba(1, 1, 1, 0.035)
                        ctx.fillRect(0, 0, width, height)
                        ctx.strokeStyle = Qt.rgba(1, 1, 1, 0.10)
                        ctx.lineWidth = 1
                        for (let i = 1; i < 4; ++i) {
                            const y = height * i / 4
                            ctx.beginPath()
                            ctx.moveTo(0, y)
                            ctx.lineTo(width, y)
                            ctx.stroke()
                        }
                        const list = speedCurveCanvas.points
                        if (list.length === 0)
                            return
                        ctx.strokeStyle = Qt.rgba(0.36, 0.78, 0.98, 0.9)
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        for (let i = 0; i < list.length; ++i) {
                            const p = speedCurveCanvas.pointToPixel(list[i])
                            if (i === 0)
                                ctx.moveTo(p.x, p.y)
                            else
                                ctx.lineTo(p.x, p.y)
                        }
                        ctx.stroke()
                        for (let i = 0; i < list.length; ++i) {
                            const p = speedCurveCanvas.pointToPixel(list[i])
                            ctx.beginPath()
                            ctx.arc(p.x, p.y, i === speedCurveMouse.selectedPoint ? 5 : 4,
                                    0, Math.PI * 2)
                            ctx.fillStyle = i === speedCurveMouse.selectedPoint
                                    ? Qt.rgba(0.98, 0.72, 0.25, 1) : Qt.rgba(0.36, 0.78, 0.98, 1)
                            ctx.fill()
                        }

                    MouseArea {
                        id: speedCurveMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        property int selectedPoint: -1
                        property int dragIndex: -1
                        property bool dragging: false
                        property var dragPoints: []

                        function sourcePoints() {
                            return root.creative.speed && root.creative.speed.points
                                    ? root.creative.speed.points : []
                        }

                        function nearest(x, y) {
                            const list = sourcePoints()
                            let best = -1
                            let bestDistance = 14
                            for (let i = 0; i < list.length; ++i) {
                                const p = speedCurveCanvas.pointToPixel(list[i])
                                const dx = p.x - x
                                const dy = p.y - y
                                const distance = Math.sqrt(dx * dx + dy * dy)
                                if (distance < bestDistance) {
                                    bestDistance = distance
                                    best = i
                                }
                            }
                            return best
                        }

                        onPressed: (mouse) => {
                            selectedPoint = nearest(mouse.x, mouse.y)
                            if (selectedPoint >= 0) {
                                dragIndex = selectedPoint
                                dragging = true
                                dragPoints = JSON.parse(JSON.stringify(sourcePoints()))
                            }
                            speedCurveCanvas.requestPaint()
                        }

                        onPositionChanged: (mouse) => {
                            if (!dragging || dragIndex < 0 || dragIndex >= dragPoints.length)
                                return
                            const list = dragPoints.slice()
                            list[dragIndex] = {
                                time: Math.max(0, Math.min(1, mouse.x / speedCurveCanvas.width)),
                                speed: Math.max(0.05, Math.min(8.0,
                                    0.05 + (1.0 - mouse.y / speedCurveCanvas.height) * 7.95)),
                                interpolation: list[dragIndex].interpolation || "linear"
                            }
                            dragPoints = list
                            speedCurveCanvas.requestPaint()
                        }

                        onReleased: {
                            if (dragging && dragPoints.length > 0 && root.hasClip)
                                App.setClipSpeedCurvePoints(root.clipInfo.clipId, dragPoints,
                                                            reverseSwitch.checked)
                            dragging = false
                            dragIndex = -1
                        }
                    }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Add point")
                        enabled: root.hasClip
                        onClicked: {
                            const points = speedCurveMouse.sourcePoints().slice()
                            points.push({ time: 0.5, speed: 1.0, interpolation: "linear" })
                            App.setClipSpeedCurvePoints(root.clipInfo.clipId, points,
                                                        reverseSwitch.checked)
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Remove point")
                        enabled: root.hasClip && speedCurveMouse.selectedPoint >= 0
                                 && speedCurveMouse.sourcePoints().length > 1
                        onClicked: {
                            const points = speedCurveMouse.sourcePoints().slice()
                            if (speedCurveMouse.selectedPoint < points.length) {
                                points.splice(speedCurveMouse.selectedPoint, 1)
                                App.setClipSpeedCurvePoints(root.clipInfo.clipId, points,
                                                            reverseSwitch.checked)
                                speedCurveMouse.selectedPoint = -1
                            }
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("100%")
                        enabled: root.hasClip
                        onClicked: App.setClipSpeedCurve(root.clipInfo.clipId, "constant",
                                                         1.0, false)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: I18n.t("Drag the curve points to edit speed; the clip duration follows the curve's average speed and every frame maps through the real source-time integral.")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                    wrapMode: Text.WordWrap
                }

                SectionLabel {
                    text: I18n.t("Transitions")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("In")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VComboBox {
                        Layout.fillWidth: true
                        model: root.transitionValues()
                        currentIndex: root.transitionIndex(root.creative.transitionIn
                                                           ? root.creative.transitionIn.type : "")
                        onActivated: if (root.hasClip)
                                         App.setClipTransition(root.clipInfo.clipId, "in",
                                                               root.transitionIdAt(currentIndex),
                                                               transitionDuration.value)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Out")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VComboBox {
                        Layout.fillWidth: true
                        model: root.transitionValues()
                        currentIndex: root.transitionIndex(root.creative.transitionOut
                                                           ? root.creative.transitionOut.type : "")
                        onActivated: if (root.hasClip)
                                         App.setClipTransition(root.clipInfo.clipId, "out",
                                                               root.transitionIdAt(currentIndex),
                                                               transitionDuration.value)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Length")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: transitionDuration
                        Layout.fillWidth: true
                        from: 1
                        to: 60
                        stepSize: 1
                        value: root.creative.transitionIn
                               && root.creative.transitionIn.durationFrames > 0
                               ? root.creative.transitionIn.durationFrames : 12
                        onPressedChanged: {
                            if (pressed || !root.hasClip)
                                return
                            const inType = root.creative.transitionIn
                                    ? root.creative.transitionIn.type : ""
                            const outType = root.creative.transitionOut
                                    ? root.creative.transitionOut.type : ""
                            if (inType.length > 0)
                                App.setClipTransition(root.clipInfo.clipId, "in", inType, value)
                            if (outType.length > 0)
                                App.setClipTransition(root.clipInfo.clipId, "out", outType, value)
                        }
                    }

                    Text {
                        Layout.preferredWidth: 32
                        text: Math.round(transitionDuration.value) + "f"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                SectionLabel {
                    id: effectsSection
                    text: I18n.t("Effects")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VTextField {
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Search effects…")
                        text: root.effectSearch
                        onTextChanged: root.effectSearch = text
                    }

                    VComboBox {
                        Layout.preferredWidth: 132
                        model: root.effectCategories
                        currentIndex: root.effectCategoryIndex
                        onActivated: root.effectCategoryIndex = currentIndex
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VComboBox {
                        id: effectCombo
                        Layout.fillWidth: true
                        model: {
                            const ids = root.effectFilteredIds()
                            const out = []
                            for (let i = 0; i < ids.length; ++i)
                                out.push(root.effectLabel(ids[i]))
                            return out
                        }
                    }

                    VButton {
                        compact: true
                        text: I18n.t("Add")
                        enabled: root.hasClip && root.effectFilteredIds().length > 0
                        onClicked: root.addFilteredEffect(effectCombo.currentIndex)
                    }

                    VButton {
                        compact: true
                        text: I18n.t("Paste")
                        enabled: root.hasClip && root.copiedEffectJson.length > 0
                        onClicked: {
                            const instance = JSON.parse(root.copiedEffectJson)
                            App.addCreativeEffectInstance(root.clipInfo.clipId, instance)
                        }
                    }
                }

                Repeater {
                    model: root.effectInstances

                    delegate: Rectangle {
                        id: effectCard
                        required property var modelData
                        property var instance: modelData
                        property var definition: root.effectDefinition(instance.effectId)
                        property bool expanded: true

                        Layout.fillWidth: true
                        implicitHeight: effectLayout.implicitHeight + Theme.space3
                        radius: Theme.radiusSm
                        color: Theme.surfaceAlt
                        border.width: 1
                        border.color: Theme.border

                        ColumnLayout {
                            id: effectLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Theme.space2 + 2
                            spacing: Theme.space2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space2

                                VIconButton {
                                    compact: true
                                    iconName: effectCard.expanded ? "chevron-down" : "chevron-right"
                                    tooltip: effectCard.expanded ? I18n.t("Collapse") : I18n.t("Expand")
                                    onClicked: effectCard.expanded = !effectCard.expanded
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: effectCard.definition
                                          ? I18n.t(effectCard.definition.name)
                                          : effectCard.instance.effectId
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSmall
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                VSwitch {
                                    checked: effectCard.instance.enabled
                                    onToggled: App.setCreativeEffectEnabled(root.clipInfo.clipId,
                                                                            effectCard.instance.id,
                                                                            checked)
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                VButton {
                                    compact: true
                                    text: I18n.t("↑")
                                    tooltip: I18n.t("Move earlier")
                                    onClicked: App.moveCreativeEffect(root.clipInfo.clipId,
                                                                      effectCard.instance.id, -1)
                                }

                                VButton {
                                    compact: true
                                    text: I18n.t("↓")
                                    tooltip: I18n.t("Move later")
                                    onClicked: App.moveCreativeEffect(root.clipInfo.clipId,
                                                                      effectCard.instance.id, 1)
                                }

                                VIconButton {
                                    compact: true
                                    iconName: "copy"
                                    tooltip: I18n.t("Duplicate effect")
                                    onClicked: App.duplicateCreativeEffect(
                                                   root.clipInfo.clipId, effectCard.instance.id)
                                }

                                VIconButton {
                                    compact: true
                                    iconName: "layers"
                                    tooltip: I18n.t("Copy settings")
                                    onClicked: root.copiedEffectJson =
                                               JSON.stringify(effectCard.instance)
                                }

                                VIconButton {
                                    compact: true
                                    iconName: "undo"
                                    tooltip: I18n.t("Reset parameters")
                                    onClicked: App.resetCreativeEffect(root.clipInfo.clipId,
                                                                       effectCard.instance.id)
                                }

                                Item { Layout.fillWidth: true }

                                VIconButton {
                                    compact: true
                                    iconName: "trash"
                                    tooltip: I18n.t("Remove effect")
                                    onClicked: App.removeCreativeEffect(root.clipInfo.clipId,
                                                                        effectCard.instance.id)
                                }
                            }

                            Repeater {
                                visible: effectCard.expanded
                                model: effectCard.definition ? effectCard.definition.parameters : []

                                delegate: ColumnLayout {
                                    id: parameterLayout
                                    required property var modelData
                                    property var parameter: modelData

                                    Layout.fillWidth: true
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space2

                                        Text {
                                            Layout.fillWidth: true
                                            text: parameterLayout.parameter.label
                                            color: Theme.textSecondary
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontMicro
                                            elide: Text.ElideRight
                                        }

                                        VSwitch {
                                            visible: parameterLayout.parameter.type === "bool"
                                            checked: root.parameterValue(effectCard.instance,
                                                                         parameterLayout.parameter)
                                            onToggled: App.setCreativeEffectParameter(
                                                           root.clipInfo.clipId,
                                                           effectCard.instance.id,
                                                           parameterLayout.parameter.id, checked)
                                        }

                                        VTextField {
                                            visible: parameterLayout.parameter.type === "color"
                                                     || parameterLayout.parameter.type === "text"
                                            Layout.preferredWidth: 120
                                            text: root.parameterValue(effectCard.instance,
                                                                      parameterLayout.parameter)
                                            onEditingFinished: App.setCreativeEffectParameter(
                                                                   root.clipInfo.clipId,
                                                                   effectCard.instance.id,
                                                                   parameterLayout.parameter.id,
                                                                   text)
                                        }

                                        VComboBox {
                                            visible: parameterLayout.parameter.type === "enum"
                                            Layout.preferredWidth: 140
                                            model: parameterLayout.parameter.options
                                            currentIndex: Math.max(0,
                                                parameterLayout.parameter.options.indexOf(
                                                    root.parameterValue(effectCard.instance,
                                                                        parameterLayout.parameter)))
                                            onActivated: App.setCreativeEffectParameter(
                                                             root.clipInfo.clipId,
                                                             effectCard.instance.id,
                                                             parameterLayout.parameter.id,
                                                             currentText)
                                        }
                                    }

                                    Slider {
                                        Layout.fillWidth: true
                                        visible: parameterLayout.parameter.type !== "bool"
                                                 && parameterLayout.parameter.type !== "color"
                                                 && parameterLayout.parameter.type !== "text"
                                                 && parameterLayout.parameter.type !== "enum"
                                        from: parameterLayout.parameter.minimum
                                        to: parameterLayout.parameter.maximum
                                        stepSize: parameterLayout.parameter.step > 0
                                                  ? parameterLayout.parameter.step : 0.01
                                        value: Number(root.parameterValue(effectCard.instance,
                                                                           parameterLayout.parameter))
                                        onPressedChanged: {
                                            if (!pressed)
                                                App.setCreativeEffectParameter(
                                                    root.clipInfo.clipId,
                                                    effectCard.instance.id,
                                                    parameterLayout.parameter.id, value)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                SectionLabel {
                    id: transformSection
                    text: I18n.t("Transform")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("Layer transform")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VSwitch {
                        checked: root.creative.transform ? root.creative.transform.enabled : false
                        onToggled: root.updateTransform({ enabled: checked })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.transform && root.creative.transform.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("X")
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: -1
                        to: 1
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.positionX : 0
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ positionX: value })
                    }

                    Text {
                        text: I18n.t("Y")
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: -1
                        to: 1
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.positionY : 0
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ positionY: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.transform && root.creative.transform.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Scale X")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0.1
                        to: 3
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.scaleX : 1
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ scaleX: value })
                    }

                    Text {
                        text: I18n.t("Scale Y")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0.1
                        to: 3
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.scaleY : 1
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ scaleY: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.transform && root.creative.transform.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Rotation")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: -180
                        to: 180
                        stepSize: 1
                        value: root.creative.transform ? root.creative.transform.rotation : 0
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ rotation: value })
                    }

                    Text {
                        text: I18n.t("Opacity")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.opacity : 1
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ opacity: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.transform && root.creative.transform.enabled)
                    spacing: Theme.space2

                    VSwitch {
                        text: I18n.t("Flip H")
                        checked: root.creative.transform
                                 ? root.creative.transform.flipHorizontal : false
                        onToggled: root.updateTransform({ flipHorizontal: checked })
                    }

                    VSwitch {
                        text: I18n.t("Flip V")
                        checked: root.creative.transform ? root.creative.transform.flipVertical
                                                         : false
                        onToggled: root.updateTransform({ flipVertical: checked })
                    }

                    VSwitch {
                        text: I18n.t("Keep aspect")
                        checked: root.creative.transform ? root.creative.transform.keepAspect
                                                         : true
                        onToggled: root.updateTransform({ keepAspect: checked })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.transform && root.creative.transform.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Crop L/T/R/B")
                        Layout.preferredWidth: 86
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Repeater {
                        model: ["cropLeft", "cropTop", "cropRight", "cropBottom"]

                        delegate: Slider {
                            required property string modelData
                            Layout.fillWidth: true
                            from: 0
                            to: 0.49
                            stepSize: 0.01
                            value: root.creative.transform
                                   ? root.creative.transform[modelData] : 0
                            onPressedChanged: {
                                if (pressed || !root.creative.transform)
                                    return
                                const patch = ({})
                                patch[modelData] = value
                                root.updateTransform(patch)
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.transform && root.creative.transform.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Anchor X/Y")
                        Layout.preferredWidth: 74
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.anchorX : 0.5
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ anchorX: value })
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: root.creative.transform ? root.creative.transform.anchorY : 0.5
                        onPressedChanged: if (!pressed && root.creative.transform)
                                              root.updateTransform({ anchorY: value })
                    }
                }

                SectionLabel {
                    id: textSection
                    text: I18n.t("Text")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("Text layer")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VSwitch {
                        checked: root.creative.text ? root.creative.text.enabled : false
                        onToggled: {
                            if (!root.hasClip)
                                return
                            const layer = root.creative.text || ({})
                            layer.enabled = checked
                            layer.text = layer.text !== undefined && layer.text.length > 0
                                    ? layer.text : "Your title"
                            App.setClipText(root.clipInfo.clipId, layer)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VComboBox {
                        id: textPresetCombo
                        Layout.fillWidth: true
                        model: {
                            const list = root.textPresets()
                            const out = []
                            for (let i = 0; i < list.length; ++i)
                                out.push(list[i].name)
                            return out
                        }
                    }

                    VButton {
                        compact: true
                        text: I18n.t("Apply")
                        enabled: root.hasClip && textPresetCombo.currentIndex >= 0
                        onClicked: {
                            const list = root.textPresets()
                            if (textPresetCombo.currentIndex < list.length)
                                App.applyCreativePreset(root.clipInfo.clipId,
                                                        list[textPresetCombo.currentIndex].id)
                        }
                    }
                }

                VTextField {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    text: root.creative.text ? root.creative.text.text : ""
                    placeholderText: I18n.t("Text content")
                    onEditingFinished: root.updateText({ text: text })
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    VComboBox {
                        Layout.fillWidth: true
                        model: root.catalog.fonts || ["Inter"]
                        currentIndex: {
                            const fonts = root.catalog.fonts || ["Inter"]
                            const index = fonts.indexOf(root.creative.text
                                                        ? root.creative.text.fontFamily : "Inter")
                            return index >= 0 ? index : 0
                        }
                        onActivated: root.updateText({ fontFamily: currentText })
                    }

                    VComboBox {
                        Layout.preferredWidth: 84
                        model: [300, 400, 500, 600, 700, 800, 900]
                        currentIndex: {
                            const weights = [300, 400, 500, 600, 700, 800, 900]
                            const index = weights.indexOf(root.creative.text
                                                          ? root.creative.text.fontWeight : 700)
                            return index >= 0 ? index : 4
                        }
                        onActivated: root.updateText({ fontWeight: [300, 400, 500, 600, 700, 800,
                                                                     900][currentIndex] })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    VTextField {
                        Layout.fillWidth: true
                        placeholderText: "#FFFFFFFF"
                        text: root.creative.text ? root.creative.text.color : "#FFFFFFFF"
                        onEditingFinished: root.updateText({ color: text })
                    }

                    VSwitch {
                        text: I18n.t("Italic")
                        checked: root.creative.text ? root.creative.text.italic : false
                        onToggled: root.updateText({ italic: checked })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Size")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textSizeSlider
                        Layout.fillWidth: true
                        from: 12
                        to: 240
                        stepSize: 1
                        value: root.creative.text ? root.creative.text.fontSize : 72
                        onPressedChanged: {
                            if (pressed || !root.hasClip || !root.creative.text)
                                return
                            root.updateText({ fontSize: value })
                        }
                    }

                    Text {
                        Layout.preferredWidth: 34
                        text: Math.round(textSizeSlider.value)
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    VComboBox {
                        Layout.fillWidth: true
                        model: ["left", "center", "right"]
                        currentIndex: {
                            const index = ["left", "center", "right"].indexOf(
                                              root.creative.text
                                              ? root.creative.text.alignment : "center")
                            return index >= 0 ? index : 1
                        }
                        onActivated: root.updateText({ alignment: currentText })
                    }

                    VTextField {
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Wrap width (px)")
                        text: root.creative.text ? root.creative.text.wrapWidth : 0
                        onEditingFinished: root.updateText({ wrapWidth: Number(text) || 0 })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("X")
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        id: textPosX
                        Layout.fillWidth: true
                        from: -0.5
                        to: 1.5
                        stepSize: 0.01
                        value: root.creative.text ? root.creative.text.positionX : 0.5
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ positionX: value })
                    }

                    Text {
                        text: I18n.t("Y")
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        id: textPosY
                        Layout.fillWidth: true
                        from: -0.5
                        to: 1.5
                        stepSize: 0.01
                        value: root.creative.text ? root.creative.text.positionY : 0.85
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ positionY: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Rotate")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textRotation
                        Layout.fillWidth: true
                        from: -180
                        to: 180
                        stepSize: 1
                        value: root.creative.text ? root.creative.text.rotation : 0
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ rotation: value })
                    }

                    Text {
                        text: I18n.t("Opacity")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textOpacity
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: root.creative.text ? root.creative.text.opacity : 1
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ opacity: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Letter")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textLetter
                        Layout.fillWidth: true
                        from: -10
                        to: 48
                        stepSize: 0.5
                        value: root.creative.text ? root.creative.text.letterSpacing : 0
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ letterSpacing: value })
                    }

                    Text {
                        text: I18n.t("Line")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textLine
                        Layout.fillWidth: true
                        from: 0.6
                        to: 2.5
                        stepSize: 0.05
                        value: root.creative.text ? root.creative.text.lineSpacing : 1.1
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ lineSpacing: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    VSwitch {
                        text: I18n.t("Outline")
                        checked: root.creative.text ? root.creative.text.outlineEnabled : false
                        onToggled: root.updateText({ outlineEnabled: checked })
                    }

                    Slider {
                        id: textOutline
                        Layout.fillWidth: true
                        from: 0
                        to: 12
                        stepSize: 0.25
                        value: root.creative.text ? root.creative.text.outlineWidth : 2
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ outlineWidth: value })
                    }

                    VSwitch {
                        text: I18n.t("Shadow")
                        checked: root.creative.text ? root.creative.text.shadowEnabled : true
                        onToggled: root.updateText({ shadowEnabled: checked })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Shadow blur")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textShadow
                        Layout.fillWidth: true
                        from: 0
                        to: 40
                        stepSize: 0.5
                        value: root.creative.text ? root.creative.text.shadowBlur : 8
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ shadowBlur: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.text && root.creative.text.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Background")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: textBackground
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: root.creative.text ? root.creative.text.backgroundOpacity : 0
                        onPressedChanged: if (!pressed && root.creative.text)
                                              root.updateText({ backgroundOpacity: value })
                    }

                    VTextField {
                        Layout.preferredWidth: 104
                        placeholderText: "#AARRGGBB"
                        text: root.creative.text ? root.creative.text.backgroundColor : "#00000000"
                        onEditingFinished: root.updateText({ backgroundColor: text })
                    }
                }

                SectionLabel {
                    id: maskSection
                    text: I18n.t("Mask")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("Clip mask")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    VSwitch {
                        checked: root.creative.mask ? root.creative.mask.enabled : false
                        onToggled: {
                            if (!root.hasClip)
                                return
                            const mask = root.creative.mask || ({})
                            mask.enabled = checked
                            App.setClipMask(root.clipInfo.clipId, mask)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.mask && root.creative.mask.enabled)
                    spacing: Theme.space2

                    VComboBox {
                        Layout.fillWidth: true
                        model: root.catalog.maskShapes
                        currentIndex: root.shapeIndex(root.creative.mask
                                                      ? root.creative.mask.shape : "rectangle")
                        onActivated: {
                            const shape = root.shapeAt(currentIndex)
                            const patch = { shape: shape }
                            if (shape === "polygon"
                                    && (!root.creative.mask
                                        || !root.creative.mask.points
                                        || root.creative.mask.points.length < 3)) {
                                patch.points = [[0.5, 0.05], [0.95, 0.35], [0.8, 0.95],
                                                [0.2, 0.95], [0.05, 0.35]]
                            }
                            root.updateMask(patch)
                        }
                    }

                    VSwitch {
                        text: I18n.t("Invert")
                        checked: root.creative.mask ? root.creative.mask.invert : false
                        onToggled: {
                            const mask = root.creative.mask || ({})
                            mask.invert = checked
                            App.setClipMask(root.clipInfo.clipId, mask)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.mask && root.creative.mask.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Feather")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: maskFeather
                        Layout.fillWidth: true
                        from: 0
                        to: 0.5
                        stepSize: 0.01
                        value: root.creative.mask ? root.creative.mask.feather : 0
                        onPressedChanged: {
                            if (pressed || !root.hasClip || !root.creative.mask)
                                return
                            const mask = root.creative.mask
                            mask.feather = value
                            App.setClipMask(root.clipInfo.clipId, mask)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.mask && root.creative.mask.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("X/Y")
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: -0.5
                        to: 1
                        stepSize: 0.01
                        value: root.creative.mask ? root.creative.mask.x : 0.2
                        onPressedChanged: if (!pressed && root.creative.mask)
                                              root.updateMask({ x: value })
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: -0.5
                        to: 1
                        stepSize: 0.01
                        value: root.creative.mask ? root.creative.mask.y : 0.2
                        onPressedChanged: if (!pressed && root.creative.mask)
                                              root.updateMask({ y: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.mask && root.creative.mask.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("W/H")
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0.02
                        to: 1.5
                        stepSize: 0.01
                        value: root.creative.mask ? root.creative.mask.width : 0.6
                        onPressedChanged: if (!pressed && root.creative.mask)
                                              root.updateMask({ width: value })
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0.02
                        to: 1.5
                        stepSize: 0.01
                        value: root.creative.mask ? root.creative.mask.height : 0.6
                        onPressedChanged: if (!pressed && root.creative.mask)
                                              root.updateMask({ height: value })
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!(root.creative.mask && root.creative.mask.enabled)
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Rotate")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: -180
                        to: 180
                        stepSize: 1
                        value: root.creative.mask ? root.creative.mask.rotation : 0
                        onPressedChanged: if (!pressed && root.creative.mask)
                                              root.updateMask({ rotation: value })
                    }

                    Text {
                        text: I18n.t("Opacity")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: root.creative.mask ? root.creative.mask.opacity : 1
                        onPressedChanged: if (!pressed && root.creative.mask)
                                              root.updateMask({ opacity: value })
                    }
                }

                SectionLabel {
                    id: beatsSection
                    text: I18n.t("Beats")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    Text {
                        text: I18n.t("Sensitivity")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: beatSensitivitySlider
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.05
                        value: root.beatSensitivity
                        onMoved: root.beatSensitivity = value
                    }

                    Text {
                        Layout.preferredWidth: 32
                        text: Math.round(beatSensitivitySlider.value * 100) + "%"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Analyze audio")
                        enabled: root.hasClip
                        onClicked: {
                            const result = App.analyzeAudioBeats(root.clipInfo.assetId,
                                                                 root.beatSensitivity)
                            if (!result.ok)
                                App.showToast(result.error || "Beat analysis could not start.",
                                              "error")
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Clear")
                        enabled: root.hasClip && (root.beatData.markers || []).length > 0
                        onClicked: App.clearClipBeats(root.clipInfo.clipId)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: {
                        const markers = root.beatData.markers || []
                        if (markers.length === 0)
                            return "No beat markers yet. Analysis runs in the background."
                        const bpm = root.beatData.bpm || 0
                        return markers.length + " markers · "
                               + (bpm > 0 ? bpm.toFixed(1) + " BPM" : "tempo not estimated")
                    }
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Previous beat")
                        enabled: (root.beatData.markers || []).length > 0
                        onClicked: root.seekBeat(-1)
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Next beat")
                        enabled: (root.beatData.markers || []).length > 0
                        onClicked: root.seekBeat(1)
                    }
                }

                SectionLabel {
                    id: keyframesSection
                    text: I18n.t("Keyframes")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VComboBox {
                        id: channelCombo
                        Layout.fillWidth: true
                        model: root.keyframeChannels()
                        currentIndex: {
                            const index = root.keyframeChannels().indexOf(root.activeChannel)
                            return index >= 0 ? index : 0
                        }
                        onActivated: {
                            root.activeChannel = root.keyframeChannels()[currentIndex]
                            root.selectedKeyFrame = -1
                            keyCanvas.requestPaint()
                        }
                    }

                    VButton {
                        compact: true
                        text: I18n.t("Add key")
                        enabled: root.hasClip && channelCombo.currentIndex >= 0
                        onClicked: {
                            const frame = Math.max(0, App.timelineModel.playheadFrame
                                                      - root.clipInfo.startFrame)
                            const value = root.currentChannelValue()
                            App.setClipKeyframe(root.clipInfo.clipId, root.activeChannel, frame,
                                                value, "linear")
                            root.selectedKeyFrame = frame
                            keyCanvas.requestPaint()
                        }
                    }
                }

                Canvas {
                    id: keyCanvas
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.fillStyle = Qt.rgba(1, 1, 1, 0.035)
                        ctx.fillRect(0, 0, width, height)
                        const duration = Math.max(1, root.clipInfo.durationFrames || 1)
                        ctx.strokeStyle = Qt.rgba(1, 1, 1, 0.12)
                        ctx.lineWidth = 1
                        ctx.beginPath()
                        ctx.moveTo(0, height / 2)
                        ctx.lineTo(width, height / 2)
                        ctx.stroke()

                        const keys = root.channelKeys(root.activeChannel)
                        for (let i = 0; i < keys.length; ++i) {
                            const x = Math.max(0, Math.min(width,
                                                           keys[i].frame / duration * width))
                            const y = height / 2
                            const selected = Math.abs(keys[i].frame - root.selectedKeyFrame) < 0.01
                            ctx.beginPath()
                            ctx.moveTo(x, y - (selected ? 7 : 5))
                            ctx.lineTo(x + (selected ? 7 : 5), y)
                            ctx.lineTo(x, y + (selected ? 7 : 5))
                            ctx.lineTo(x - (selected ? 7 : 5), y)
                            ctx.closePath()
                            ctx.fillStyle = selected ? Qt.rgba(0.98, 0.72, 0.25, 1)
                                                     : Qt.rgba(0.36, 0.78, 0.98, 1)
                            ctx.fill()
                        }

                        const playhead = (App.timelineModel.playheadFrame
                                          - root.clipInfo.startFrame) / duration
                        if (playhead >= 0 && playhead <= 1) {
                            ctx.strokeStyle = Qt.rgba(1, 1, 1, 0.8)
                            ctx.beginPath()
                            ctx.moveTo(playhead * width, 0)
                            ctx.lineTo(playhead * width, height)
                            ctx.stroke()
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: (mouse) => {
                            if (!root.hasClip)
                                return
                            const duration = Math.max(1, root.clipInfo.durationFrames || 1)
                            const frame = Math.max(0, Math.min(duration,
                                                              mouse.x / keyCanvas.width * duration))
                            const key = root.selectNearestKey(frame)
                            if (key)
                                root.seekToLocalFrame(key.frame)
                            keyCanvas.requestPaint()
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    visible: root.selectedKey() !== null

                    Text {
                        text: I18n.t("Frame")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }

                    Slider {
                        id: keyFrameSlider
                        Layout.fillWidth: true
                        from: 0
                        to: Math.max(1, root.clipInfo.durationFrames || 1)
                        stepSize: 1
                        value: root.selectedKey() ? root.selectedKey().frame : 0
                        onPressedChanged: {
                            if (pressed || !root.hasClip || !root.selectedKey())
                                return
                            const key = root.selectedKey()
                            App.moveClipKeyframe(root.clipInfo.clipId, root.activeChannel,
                                                 key.frame, value)
                            root.selectedKeyFrame = value
                            root.seekToLocalFrame(value)
                            keyCanvas.requestPaint()
                        }
                    }

                    Text {
                        Layout.preferredWidth: 34
                        text: Math.round(keyFrameSlider.value) + "f"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontMicro
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    visible: root.selectedKey() !== null

                    VTextField {
                        Layout.preferredWidth: 96
                        placeholderText: I18n.t("Value")
                        text: root.selectedKey() ? root.selectedKey().value : ""
                        onEditingFinished: {
                            const key = root.selectedKey()
                            if (!key || !root.hasClip)
                                return
                            App.setClipKeyframe(root.clipInfo.clipId, root.activeChannel,
                                                key.frame, Number(text),
                                                key.interpolation || "linear")
                        }
                    }

                    VComboBox {
                        Layout.fillWidth: true
                        model: root.catalog.interpolations || ["linear"]
                        currentIndex: {
                            const list = root.catalog.interpolations || ["linear"]
                            const key = root.selectedKey()
                            const index = list.indexOf(key ? key.interpolation : "linear")
                            return index >= 0 ? index : 0
                        }
                        onActivated: {
                            const key = root.selectedKey()
                            if (!key || !root.hasClip)
                                return
                            App.setClipKeyframe(root.clipInfo.clipId, root.activeChannel,
                                                key.frame, key.value, currentText)
                        }
                    }

                    VIconButton {
                        compact: true
                        iconName: "trash"
                        tooltip: I18n.t("Delete keyframe")
                        onClicked: {
                            const key = root.selectedKey()
                            if (!key || !root.hasClip)
                                return
                            App.removeClipKeyframe(root.clipInfo.clipId, root.activeChannel,
                                                   key.frame)
                            root.selectedKeyFrame = -1
                            keyCanvas.requestPaint()
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Previous")
                        enabled: root.channelKeys(root.activeChannel).length > 0
                        onClicked: {
                            const keys = root.channelKeys(root.activeChannel)
                            const current = root.selectedKeyFrame >= 0
                                    ? root.selectedKeyFrame
                                    : Math.max(0, App.timelineModel.playheadFrame
                                                  - root.clipInfo.startFrame)
                            let best = null
                            for (let i = 0; i < keys.length; ++i) {
                                if (keys[i].frame < current - 0.01
                                        && (!best || keys[i].frame > best.frame))
                                    best = keys[i]
                            }
                            if (best) {
                                root.selectedKeyFrame = best.frame
                                root.seekToLocalFrame(best.frame)
                                keyCanvas.requestPaint()
                            }
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Next")
                        enabled: root.channelKeys(root.activeChannel).length > 0
                        onClicked: {
                            const keys = root.channelKeys(root.activeChannel)
                            const current = root.selectedKeyFrame >= 0
                                    ? root.selectedKeyFrame
                                    : Math.max(0, App.timelineModel.playheadFrame
                                                  - root.clipInfo.startFrame)
                            let best = null
                            for (let i = 0; i < keys.length; ++i) {
                                if (keys[i].frame > current + 0.01
                                        && (!best || keys[i].frame < best.frame))
                                    best = keys[i]
                            }
                            if (best) {
                                root.selectedKeyFrame = best.frame
                                root.seekToLocalFrame(best.frame)
                                keyCanvas.requestPaint()
                            }
                        }
                    }
                }

                Repeater {
                    model: root.animationChannels

                    delegate: RowLayout {
                        id: channelRow
                        required property string modelData

                        Layout.fillWidth: true
                        spacing: Theme.space2

                        Text {
                            Layout.fillWidth: true
                            text: channelRow.modelData
                            color: channelRow.modelData === root.activeChannel
                                   ? Theme.accent : Theme.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: Theme.fontMicro
                            elide: Text.ElideRight
                        }

                        Text {
                            text: {
                                const channel = root.animationChannels[channelRow.modelData]
                                return channel && channel.keys ? channel.keys.length + " keys"
                                                               : "0 keys"
                            }
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                        }

                        VIconButton {
                            compact: true
                            iconName: "sliders"
                            tooltip: I18n.t("Edit this channel")
                            onClicked: {
                                root.activeChannel = channelRow.modelData
                                root.selectedKeyFrame = -1
                                keyCanvas.requestPaint()
                            }
                        }

                        VIconButton {
                            compact: true
                            iconName: "trash"
                            tooltip: I18n.t("Clear animation")
                            onClicked: App.clearClipAnimation(root.clipInfo.clipId,
                                                              channelRow.modelData)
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
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Split")
                        iconName: "scissors"
                        onClicked: {
                            if (!root.hasClip)
                                return
                            const created = App.timelineModel.splitClips([root.clipInfo.clipId],
                                                                          App.timelineModel.playheadFrame)
                            if (created.length > 0)
                                root.selectionRequested([created[created.length - 1]])
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Duplicate")
                        iconName: "copy"
                        onClicked: {
                            if (!root.hasClip)
                                return
                            const created = App.timelineModel.duplicateClips([root.clipInfo.clipId])
                            if (created.length > 0)
                                root.selectionRequested(created)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: I18n.t("Delete")
                        iconName: "trash"
                        variant: "danger"
                        onClicked: {
                            if (!root.hasClip)
                                return
                            const id = root.clipInfo.clipId
                            if (App.timelineModel.removeClips([id]))
                                root.clipRemoved(id)
                        }
                    }

                    VButton {
                        Layout.fillWidth: true
                        compact: true
                        text: root.hasClip && root.clipInfo.missing ? "Relink…" : "Reveal"
                        iconName: root.hasClip && root.clipInfo.missing ? "folder" : "reveal"
                        onClicked: {
                            if (!root.hasClip)
                                return
                            if (root.clipInfo.missing) {
                                root.relinkAssetId = root.clipInfo.assetId
                                relinkDialog.open()
                            } else {
                                App.revealInFileManager(root.clipInfo.filePath)
                            }
                        }
                    }
                }
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.hasAsset && !root.hasClip
            contentWidth: width
            contentHeight: mediaContent.implicitHeight + Theme.space6 * 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: VScrollBar {
                policy: ScrollBar.AsNeeded
            }

            ColumnLayout {
                id: mediaContent
                x: Theme.space4
                y: Theme.space4
                width: parent.width - Theme.space8
                spacing: Theme.space4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space3

                    Rectangle {
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        radius: Theme.radiusMd
                        color: Theme.accentFaint
                        border.width: 1
                        border.color: Theme.accentBorder

                        Icon {
                            anchors.centerIn: parent
                            name: root.typeIcon(root.asset.typeKey)
                            size: 20
                            iconOpacity: 0.85
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            Layout.fillWidth: true
                            text: root.asset.name
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSubtitle
                            font.weight: Font.DemiBold
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            maximumLineCount: 2
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                        }

                        Row {
                            spacing: Theme.space1

                            Badge {
                                text: root.asset.typeLabel
                                tone: "accent"
                            }

                            Badge {
                                visible: !root.asset.fileExists
                                text: I18n.t("Missing")
                                tone: "danger"
                            }

                            Badge {
                                visible: !root.asset.metadataReady && root.asset.probeError.length === 0
                                text: I18n.t("Reading")
                                tone: "warning"
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    visible: !root.asset.fileExists
                    implicitHeight: missingLayout.implicitHeight + Theme.space4
                    radius: Theme.radiusSm
                    color: Theme.dangerSoft
                    border.width: 1
                    border.color: Theme.dangerBorder

                    RowLayout {
                        id: missingLayout
                        anchors.fill: parent
                        anchors.margins: Theme.space2 + 2
                        spacing: Theme.space2

                        Icon {
                            name: "alert"
                            size: 16
                            Layout.alignment: Qt.AlignTop
                        }

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("The source file is missing. Reconnect it before this media can be used.")
                            color: Theme.danger
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    visible: root.asset.probeError.length > 0
                    implicitHeight: probeErrorLayout.implicitHeight + Theme.space4
                    radius: Theme.radiusSm
                    color: Theme.warningSoft
                    border.width: 1
                    border.color: Qt.alpha(Theme.warning, 0.3)

                    RowLayout {
                        id: probeErrorLayout
                        anchors.fill: parent
                        anchors.margins: Theme.space2 + 2
                        spacing: Theme.space2

                        Icon {
                            name: "warning"
                            size: 16
                            Layout.alignment: Qt.AlignTop
                        }

                        Text {
                            Layout.fillWidth: true
                            text: root.asset.probeError
                            color: Theme.warning
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMicro
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    visible: Theme.divider !== "transparent"
                    Layout.preferredHeight: 1
                    color: Theme.divider
                }

                SectionLabel {
                    text: I18n.t("Media info")
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Location")
                        value: root.asset.folderPath
                        wrap: true
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Duration")
                        value: root.asset.durationLabel
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        visible: root.asset.typeKey !== "audio"
                        label: I18n.t("Resolution")
                        value: root.asset.resolutionLabel
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        visible: root.asset.typeKey === "video" && root.asset.frameRate > 0
                        label: I18n.t("Frame rate")
                        value: root.asset.frameRateLabel
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        visible: root.asset.videoCodec.length > 0
                        label: I18n.t("Video codec")
                        value: root.asset.videoCodec
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Audio")
                        value: root.asset.audioLabel
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("File size")
                        value: root.asset.fileSizeLabel
                        labelWidth: 78
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Added")
                        value: root.asset.addedAt
                        labelWidth: 78
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.space1
                }

                VButton {
                    Layout.fillWidth: true
                    visible: !root.asset.fileExists
                    text: I18n.t("Relink source…")
                    iconName: "folder"
                    variant: "secondary"
                    onClicked: {
                        root.relinkAssetId = root.asset.id
                        relinkDialog.open()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space2

                    VButton {
                        Layout.fillWidth: true
                        text: I18n.t("Reveal in Files")
                        iconName: "reveal"
                        variant: "secondary"
                        onClicked: App.revealInFileManager(root.asset.filePath)
                    }

                    VButton {
                        Layout.fillWidth: true
                        text: I18n.t("Remove")
                        iconName: "trash"
                        variant: "danger"
                        onClicked: {
                            if (App.removeMedia(root.asset.id))
                                root.mediaRemoved(root.asset.id)
                        }
                    }
                }
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.hasAsset && !root.hasClip
            contentWidth: width
            contentHeight: projectContent.implicitHeight + Theme.space6 * 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: VScrollBar {
                policy: ScrollBar.AsNeeded
            }

            ColumnLayout {
                id: projectContent
                x: Theme.space4
                y: Theme.space4
                width: parent.width - Theme.space8
                spacing: Theme.space3

                SectionLabel {
                    text: I18n.t("Project")
                }

                Text {
                    Layout.fillWidth: true
                    text: App.project ? App.project.name : I18n.t("Untitled Project")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontHeading
                    font.weight: Font.DemiBold
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    maximumLineCount: 2
                    textFormat: Text.PlainText
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Resolution")
                        value: App.project ? App.project.settings.resolutionLabel : "—"
                        labelWidth: 82
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Aspect ratio")
                        value: App.project ? App.project.settings.aspectRatioLabel : "—"
                        labelWidth: 82
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Frame rate")
                        value: App.project ? App.project.settings.frameRateLabel : "—"
                        labelWidth: 82
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Audio")
                        value: App.project ? App.project.settings.audioSampleRateLabel : "—"
                        labelWidth: 82
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Media")
                        value: App.mediaCount + (App.mediaCount === 1 ? " item" : " items")
                        labelWidth: 82
                    }
                    MetaRow {
                        Layout.fillWidth: true
                        label: I18n.t("Format")
                        value: "Veyra project · v" + App.projectFormatVersion
                        labelWidth: 82
                    }
                }

                VButton {
                    Layout.fillWidth: true
                    text: I18n.t("Project settings")
                    iconName: "sliders"
                    variant: "secondary"
                    onClicked: root.projectSettingsRequested()
                }
            }
        }
    }

    Connections {
        target: App

        function onCreativeChanged() {
            root.creativeTick++
            keyCanvas.requestPaint()
            speedCurveCanvas.requestPaint()
        }

        function onBeatsChanged() {
            root.creativeTick++
        }
    }

    Connections {
        target: App.timelineModel

        function onPlayheadFrameChanged() {
            keyCanvas.requestPaint()
        }

        function onChanged() {
            keyCanvas.requestPaint()
            speedCurveCanvas.requestPaint()
        }
    }

    FileDialog {
        id: importPresetDialog
        title: I18n.t("Import creative preset")
        fileMode: FileDialog.OpenFile
        currentFolder: App.defaultFolderUrl()
        nameFilters: ["Veyra preset (*.json *.veyra-preset)", "All files (*)"]
        onAccepted: {
            const result = App.importCreativePreset(selectedFile)
            if (!result.ok)
                App.showToast(result.error || "The preset could not be imported.", "error")
            else
                App.showToast("Preset imported.", "success")
        }
    }

    FileDialog {
        id: exportPresetDialog
        property string currentPresetId: ""
        title: I18n.t("Export creative preset")
        fileMode: FileDialog.SaveFile
        currentFolder: App.defaultFolderUrl()
        defaultSuffix: "json"
        nameFilters: ["Veyra preset (*.json)", "All files (*)"]
        onAccepted: {
            const result = App.exportCreativePreset(exportPresetDialog.currentPresetId,
                                                    selectedFile)
            if (!result.ok)
                App.showToast(result.error || "The preset could not be exported.", "error")
            else
                App.showToast("Preset exported.", "success")
        }
    }

    FileDialog {
        id: relinkDialog
        title: I18n.t("Relink media source")
        fileMode: FileDialog.OpenFile
        currentFolder: App.defaultFolderUrl()
        nameFilters: [
            "All supported media (*.mp4 *.mov *.mkv *.webm *.avi *.m4v *.mpg *.mpeg *.mts *.m2ts *.3gp *.ogv *.flv *.wmv *.ts *.mp3 *.wav *.flac *.aac *.m4a *.ogg *.opus *.wma *.aiff *.aif *.alac *.oga *.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.avif *.heic *.heif *.gif)",
            "All files (*)"
        ]
        onAccepted: {
            const result = App.relinkMedia(root.relinkAssetId, selectedFile)
            if (!result.ok)
                App.showToast(result.error || "The media could not be relinked.", "error")
        }
    }
}
