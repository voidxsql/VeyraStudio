import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

/// The library is Veyra's Concat-inspired creation surface: one rail that
/// switches between the media bin, text, transitions, effects, filters and
/// templates. Everything applies to the selected clip through the same
/// creative facade the inspector uses, so the library is a shortcut rather
/// than a second document model.
Rectangle {
    id: root

    property string selectedId: ""
    property string selectedClipId: ""
    property bool dropActive: false

    property int activeTab: 0
    property int mediaCategory: 0
    property int effectCategory: 0
    property string effectQuery: ""
    property string transitionSide: "in"
    property int creativeTick: 0

    property string contextAssetId: ""
    property string contextFilePath: ""
    property string contextMediaType: ""

    // Text tab state: the chosen font and sample follow the drag payload so a
    // title can be dropped straight onto a clip with the right typography.
    property string textFontFamily: "Inter"
    property string textSample: "Seu título aqui"

    signal mediaSelected(string assetId)
    signal importRequested()
    signal musicRequested()
    signal captionsRequested()
    signal mediaDropped(var urls)

    readonly property var tabs: {
        App.settings.language
        return [
            { "icon": "media",       "label": I18n.t("Media"),       "short": I18n.t("Media") },
            { "icon": "text",        "label": I18n.t("Text"),        "short": I18n.t("Text") },
            { "icon": "transitions", "label": I18n.t("Transitions"), "short": I18n.t("Trans") },
            { "icon": "effects",     "label": I18n.t("Effects"),     "short": I18n.t("Effects") },
            { "icon": "filters",     "label": I18n.t("Filters"),     "short": I18n.t("Filters") },
            { "icon": "templates",   "label": I18n.t("Templates"),   "short": I18n.t("Templates") }
        ]
    }
    readonly property var mediaCategoryLabels: {
        App.settings.language
        return [I18n.t("All"), I18n.t("Video"), I18n.t("Audio"), I18n.t("Images")]
    }
    readonly property var mediaCategoryKeys: ["", "video", "audio", "image"]

    readonly property var catalog: {
        root.creativeTick
        return App.creativeCatalog()
    }
    readonly property var effects: root.catalog.effects || []
    readonly property var transitions: root.catalog.transitions || []
    readonly property var presets: root.catalog.presets || []
    readonly property var fontFamilies: root.catalog.fonts || []

    readonly property var effectCategories: {
        const out = ["All"]
        for (let i = 0; i < root.effects.length; ++i) {
            if (out.indexOf(root.effects[i].category) < 0)
                out.push(root.effects[i].category)
        }
        return out
    }

    readonly property var filteredEffects: {
        const out = []
        const category = root.effectCategories[Math.max(0, root.effectCategory)]
        const needle = root.effectQuery.trim().toLowerCase()
        for (let i = 0; i < root.effects.length; ++i) {
            const effect = root.effects[i]
            if (category !== "All" && effect.category !== category)
                continue
            if (needle.length > 0
                    && effect.name.toLowerCase().indexOf(needle) < 0
                    && effect.description.toLowerCase().indexOf(needle) < 0)
                continue
            out.push(effect)
        }
        return out
    }

    readonly property var filterItems: {
        const out = []
        for (let i = 0; i < root.effects.length; ++i) {
            const category = root.effects[i].category
            if (category === "Color" || category === "Cinematic")
                out.push(root.effects[i])
        }
        return out
    }

    readonly property var textPresetItems: {
        const out = [{ "id": "__plain", "name": "Simple Title", "category": "text",
                       "sample": "Your title here", "fontSize": 84, "positionY": 0.80 }]
        for (let i = 0; i < root.presets.length; ++i) {
            const category = root.presets[i].category
            if (category === "text" || category === "text-animation")
                out.push(root.presets[i])
        }
        return out
    }

    readonly property var templateItems: {
        const out = []
        for (let i = 0; i < root.presets.length; ++i) {
            if (root.presets[i].category !== "text"
                    && root.presets[i].category !== "text-animation")
                out.push(root.presets[i])
        }
        return out
    }

    readonly property int transitionDuration: {
        const fps = App.timelineModel && App.timelineModel.fps > 0 ? App.timelineModel.fps : 30
        return Math.max(6, Math.round(fps * 0.5))
    }

    function iconForType(type) {
        switch (type) {
        case "video": return "video"
        case "audio": return "audio"
        case "image": return "image"
        default: return "file"
        }
    }

    function categoryColor(category) {
        switch (category) {
        case "Color": return "#7CB8F2"
        case "Blur & Focus": return "#9B7BFF"
        case "Distortion & Glitch": return "#F07178"
        case "Cinematic": return "#E8B85C"
        default: return "#9B7BFF"
        }
    }

    function toastResult(result, fallback) {
        if (!result || result.ok !== false)
            return
        App.showToast(result.error || fallback, "warning")
    }

    function requireClip() {
        if (root.selectedClipId.length > 0)
            return true
        App.showToast("Select a clip on the timeline first.", "warning")
        return false
    }

    function addEffect(effectId) {
        if (!root.requireClip())
            return
        const result = App.addCreativeEffect(root.selectedClipId, effectId)
        root.toastResult(result, "The effect could not be added.")
    }

    function applyTransition(type) {
        if (!root.requireClip())
            return
        const result = App.setClipTransition(root.selectedClipId, root.transitionSide,
                                             type, root.transitionDuration)
        root.toastResult(result, "The transition could not be applied.")
    }

    function applyTextPreset(preset) {
        if (!root.requireClip())
            return
        if (preset.id !== "__plain") {
            const presetResult = App.applyCreativePreset(root.selectedClipId, preset.id)
            root.toastResult(presetResult, "The text preset could not be applied.")
            return
        }
        const result = App.setClipText(root.selectedClipId, root.plainTextLayer(preset))
        root.toastResult(result, "The text layer could not be applied.")
    }

    function plainTextLayer(preset) {
        const sample = root.textSample.length > 0
                       ? root.textSample : (preset.sample || preset.name)
        return {
            "enabled": true,
            "text": sample,
            "fontFamily": root.textFontFamily.length > 0 ? root.textFontFamily : "Inter",
            "fontSize": preset.fontSize || 72,
            "fontWeight": preset.fontWeight || 700,
            "color": "#FFFFFF",
            "alignment": "center",
            "positionX": 0.5,
            "positionY": preset.positionY || 0.82,
            "shadowEnabled": true,
            "shadowColor": "#B4000000",
            "shadowBlur": 8,
            "shadowOffset": [3, 3]
        }
    }

    function textPayload(preset) {
        if (preset.id !== "__plain") {
            return JSON.stringify({
                "presetId": preset.id,
                "fontFamily": root.textFontFamily,
                "text": root.textSample
            })
        }
        return JSON.stringify({
            "presetId": "__plain",
            "layer": root.plainTextLayer(preset)
        })
    }

    function applyTemplate(presetId) {
        if (!root.requireClip())
            return
        const result = App.applyCreativePreset(root.selectedClipId, presetId)
        root.toastResult(result, "The template could not be applied.")
    }

    function openContext(item, assetId, filePath, mediaType) {
        contextAssetId = assetId
        contextFilePath = filePath
        contextMediaType = mediaType
        const point = item.mapToItem(root, 0, item.height)
        contextMenu.x = Math.max(Theme.space2, Math.min(root.width - contextMenu.width - Theme.space2,
                                                        point.x + 20))
        contextMenu.y = Math.max(56, Math.min(root.height - 96, point.y - 4))
        contextMenu.open()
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
        // Library header
        // ------------------------------------------------------------------
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            Layout.leftMargin: Theme.space3
            Layout.rightMargin: Theme.space2

            RowLayout {
                anchors.fill: parent
                spacing: Theme.space2

                Icon {
                    name: "library"
                    size: 16
                    iconOpacity: 0.8
                }

                Text {
                    text: I18n.t("Library")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSubtitle
                    font.weight: Font.DemiBold
                }

                Item { Layout.fillWidth: true }

                Badge {
                    visible: App.mediaCount > 0 && root.activeTab === 0
                    text: App.filteredMediaCount === App.mediaCount
                          ? App.mediaCount
                          : App.filteredMediaCount + " / " + App.mediaCount
                    tone: App.mediaFilter.length > 0 || App.mediaTypeFilter.length > 0
                          ? "accent" : "neutral"
                }

                VIconButton {
                    compact: true
                    iconName: "audio"
                    iconSize: 15
                    tooltip: I18n.t("Music library")
                    onClicked: root.musicRequested()
                }

                VIconButton {
                    compact: true
                    iconName: "import"
                    iconSize: 15
                    tooltip: I18n.t("Import media (Ctrl+I)")
                    onClicked: root.importRequested()
                }
            }
        }

        // ------------------------------------------------------------------
        // Tab rail: six creation modes, like Concat's library header.
        // ------------------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space2
            Layout.rightMargin: Theme.space2
            Layout.bottomMargin: Theme.space2
            spacing: Theme.space1

            Repeater {
                model: root.tabs

                Rectangle {
                    id: tab
                    required property int index
                    required property var modelData

                    readonly property bool active: root.activeTab === index

                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    radius: Theme.radiusSm
                    color: active ? Theme.accentFaint
                                  : tabMouse.containsMouse ? Theme.surfaceHover
                                                           : "transparent"
                    border.width: active ? 1 : 0
                    border.color: Theme.accentBorder

                    Column {
                        anchors.centerIn: parent
                        spacing: 3

                        Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            name: tab.modelData.icon
                            size: 15
                            iconOpacity: tab.active ? 1.0 : 0.60
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: tab.modelData.short
                            color: tab.active ? Theme.textPrimary : Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 8
                            font.weight: tab.active ? Font.DemiBold : Font.Medium
                        }
                    }

                    MouseArea {
                        id: tabMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.activeTab = tab.index
                    }

                    ToolTip.visible: tabMouse.containsMouse
                    ToolTip.text: tab.modelData.label
                    ToolTip.delay: 500
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider
        }

        // ------------------------------------------------------------------
        // Pages
        // ------------------------------------------------------------------
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.activeTab

            // Media ---------------------------------------------------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    Item {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.topMargin: Theme.space2
                        Layout.preferredHeight: Theme.controlHeight

                        SearchField {
                            id: searchField
                            anchors.fill: parent
                            placeholder: I18n.t("Search media…")
                            onTextChanged: {
                                if (App.mediaFilter !== text)
                                    App.setMediaFilter(text)
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.topMargin: Theme.space2
                        spacing: Theme.space1

                        Repeater {
                            model: root.mediaCategoryLabels

                            Rectangle {
                                id: chip
                                required property int index
                                required property string modelData

                                readonly property bool active: root.mediaCategory === index

                                Layout.fillWidth: true
                                Layout.preferredHeight: 26
                                radius: Theme.radiusPill
                                color: active ? Theme.accentSoft
                                              : chipMouse.containsMouse ? Theme.surfaceHover
                                                                        : Theme.surfaceAlt
                                border.width: 1
                                border.color: active ? Theme.accentBorder : Theme.border

                                Text {
                                    anchors.centerIn: parent
                                    text: chip.modelData
                                    color: chip.active ? Theme.accentHover : Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontMicro
                                    font.weight: chip.active ? Font.DemiBold : Font.Medium
                                }

                                MouseArea {
                                    id: chipMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.mediaCategory = chip.index
                                        App.setMediaTypeFilter(root.mediaCategoryKeys[chip.index])
                                    }
                                }
                            }
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.topMargin: Theme.space1

                        GridView {
                            id: mediaGrid
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space2
                            anchors.rightMargin: Theme.space2
                            anchors.bottomMargin: Theme.space2
                            clip: true
                            cellWidth: Math.max(84, Math.floor(width / 3))
                            cellHeight: 96
                            boundsBehavior: Flickable.StopAtBounds
                            model: App.mediaModel
                            visible: App.filteredMediaCount > 0
                            ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: Item {
                                id: mediaDelegate

                                readonly property bool isSelected: model.assetId === root.selectedId
                                readonly property bool isHovered: hoverArea.containsMouse
                                                                  || moreButton.hovered

                                width: GridView.view.cellWidth
                                height: GridView.view.cellHeight

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 3
                                    radius: Theme.radiusMd
                                    color: mediaDelegate.isSelected ? Theme.accentFaint
                                                                   : mediaDelegate.isHovered ? Theme.surfaceHover
                                                                                             : Theme.card
                                    border.width: 1
                                    border.color: mediaDelegate.isSelected ? Theme.accentBorder
                                                                          : Theme.border
                                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                }

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 3
                                    height: 49
                                    radius: Theme.radiusSm
                                    color: Theme.surfaceAlt
                                    clip: true

                                    Image {
                                        id: mediaThumb
                                        anchors.fill: parent
                                        source: {
                                            App.mediaCacheRevision
                                            return model.mediaType === "audio"
                                                   ? "" : App.thumbnailUrl(model.assetId)
                                        }
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: true
                                        visible: status === Image.Ready
                                    }

                                    Icon {
                                        anchors.centerIn: parent
                                        name: root.iconForType(model.mediaType)
                                        size: 22
                                        iconOpacity: 0.62
                                        visible: mediaThumb.status !== Image.Ready
                                    }

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 4
                                        width: typeIcon.implicitWidth + 6
                                        height: 15
                                        radius: 4
                                        color: Qt.alpha(Theme.bgDeep, 0.78)

                                        Icon {
                                            id: typeIcon
                                            anchors.centerIn: parent
                                            name: root.iconForType(model.mediaType)
                                            size: 9
                                            iconOpacity: 0.9
                                        }
                                    }

                                    Rectangle {
                                        visible: model.mediaType !== "image"
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 4
                                        width: durationLabel.implicitWidth + 7
                                        height: 15
                                        radius: 4
                                        color: Qt.alpha(Theme.bgDeep, 0.78)

                                        Text {
                                            id: durationLabel
                                            anchors.centerIn: parent
                                            text: model.durationLabel
                                            color: Theme.textPrimary
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 8
                                            textFormat: Text.PlainText
                                        }
                                    }
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.topMargin: 54
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    text: model.name
                                    color: model.fileExists ? Theme.textPrimary : Theme.danger
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontMicro
                                    font.weight: Font.Medium
                                    elide: Text.ElideMiddle
                                    textFormat: Text.PlainText
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.topMargin: 67
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    text: {
                                        if (!model.fileExists)
                                            return I18n.t("Missing file")
                                        if (!model.metadataReady)
                                            return model.probeError.length > 0
                                                   ? I18n.t("Metadata unavailable") : I18n.t("Reading…")
                                        let parts = [model.typeLabel]
                                        if (model.mediaType !== "image"
                                                && model.durationLabel !== "—")
                                            parts.push(model.durationLabel)
                                        if ((model.mediaType === "video"
                                                || model.mediaType === "image")
                                                && model.resolutionLabel !== "—")
                                            parts.push(model.resolutionLabel)
                                        return parts.join(" · ")
                                    }
                                    color: !model.fileExists ? Theme.danger
                                                             : (!model.metadataReady
                                                                || model.probeError.length > 0)
                                                               ? Theme.warning : Theme.textMuted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                }

                                Item {
                                    id: mediaDragProxy
                                    width: 1
                                    height: 1
                                    opacity: 0
                                    Drag.active: hoverArea.drag.active
                                    Drag.source: mediaDelegate
                                    Drag.dragType: Drag.Automatic
                                    Drag.mimeData: ({ "text/plain": "veyra-asset:" + model.assetId })
                                    Drag.hotSpot.x: hoverArea.pressX
                                    Drag.hotSpot.y: hoverArea.pressY
                                }

                                MouseArea {
                                    id: hoverArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    cursorShape: Qt.PointingHandCursor
                                    preventStealing: true
                                    drag.target: mediaDragProxy
                                    drag.threshold: 6
                                    property bool dragStarted: false
                                    property real pressX: 0
                                    property real pressY: 0
                                    onPressed: function(mouse) {
                                        dragStarted = false
                                        pressX = mouse.x
                                        pressY = mouse.y
                                    }
                                    onPositionChanged: function(mouse) {
                                        if (!dragStarted && drag.active)
                                            dragStarted = true
                                    }
                                    onClicked: function(mouse) {
                                        if (dragStarted) {
                                            dragStarted = false
                                            return
                                        }
                                        root.mediaSelected(model.assetId)
                                        if (mouse.button === Qt.RightButton)
                                            root.openContext(mediaDelegate, model.assetId,
                                                             model.filePath, model.mediaType)
                                    }
                                    onDoubleClicked: {
                                        const result = App.insertMediaAtPlayhead(model.assetId)
                                        if (!result.ok)
                                            App.showToast(result.error
                                                          || "The clip could not be added.",
                                                          "warning")
                                    }
                                }

                                VIconButton {
                                    id: moreButton
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 6
                                    visible: mediaDelegate.isHovered || mediaDelegate.isSelected
                                    compact: true
                                    iconName: "menu"
                                    iconSize: 13
                                    implicitWidth: 20
                                    implicitHeight: 20
                                    tooltip: I18n.t("Media actions")
                                    onClicked: root.openContext(mediaDelegate, model.assetId,
                                                                model.filePath, model.mediaType)
                                }

                                ToolTip.visible: delegateHover.hovered
                                ToolTip.text: model.filePath + "\n" + model.typeLabel
                                              + " · " + model.fileSizeLabel
                                ToolTip.delay: 900

                                HoverHandler { id: delegateHover }
                            }
                        }

                        EmptyState {
                            anchors.fill: parent
                            visible: App.mediaCount === 0
                            icon: "media"
                            title: I18n.t("No media yet")
                            body: I18n.t("Import video, audio or images, then drag them onto the timeline.")
                            actionText: I18n.t("Import media")
                            actionIcon: "import"
                            onActionClicked: root.importRequested()
                        }

                        EmptyState {
                            anchors.fill: parent
                            visible: App.mediaCount > 0 && App.filteredMediaCount === 0
                            icon: "search"
                            title: I18n.t("Nothing matches")
                            body: I18n.t("No media matches the current search and filter.")
                            actionText: I18n.t("Clear filters")
                            actionIcon: "close"
                            onActionClicked: {
                                searchField.text = ""
                                root.mediaCategory = 0
                                App.setMediaTypeFilter("")
                            }
                        }
                    }
                }
            }

            // Text ----------------------------------------------------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    VButton {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.topMargin: Theme.space2
                        compact: true
                        variant: "secondary"
                        text: I18n.t("Automatic captions")
                        iconName: "text"
                        iconSize: 14
                        enabled: root.selectedClipId.length > 0
                        onClicked: root.captionsRequested()
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: Theme.space2
                        text: I18n.t("Text presets")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: 2
                        Layout.bottomMargin: Theme.space2
                        text: root.selectedClipId.length > 0
                              ? "Apply a title or caption to the selected clip."
                              : "Select a clip on the timeline, then pick a style."
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                        wrapMode: Text.WordWrap
                    }

                    // Font and sample travel with every dragged text card, so
                    // dropping a title keeps the typography the user picked.
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.bottomMargin: Theme.space2
                        spacing: Theme.space1

                        VComboBox {
                            id: fontCombo
                            Layout.fillWidth: true
                            implicitHeight: 30
                            model: root.fontFamilies
                            currentIndex: {
                                const index = root.fontFamilies.indexOf(root.textFontFamily)
                                return index >= 0 ? index : 0
                            }
                            onActivated: function(index) {
                                root.textFontFamily = root.fontFamilies[index]
                            }
                        }

                        VTextField {
                            id: textSampleField
                            Layout.fillWidth: true
                            implicitHeight: 30
                            text: root.textSample
                            placeholderText: I18n.t("Texto do título")
                            onTextEdited: root.textSample = text
                        }
                    }

                    GridView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.bottomMargin: Theme.space2
                        clip: true
                        cellWidth: Math.max(120, Math.floor(width / 2))
                        cellHeight: 86
                        boundsBehavior: Flickable.StopAtBounds
                        model: root.textPresetItems
                        ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: textCard
                            required property var modelData

                            width: GridView.view.cellWidth
                            height: GridView.view.cellHeight
                            color: textMouse.containsMouse ? Theme.surfaceHover : "transparent"

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusMd
                                color: Theme.card
                                border.width: 1
                                border.color: textMouse.containsMouse ? Theme.accentBorder
                                                                      : Theme.border

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.topMargin: 10
                                    text: I18n.t("Aa")
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 26
                                    font.weight: Font.Bold
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 7
                                    anchors.leftMargin: 5
                                    anchors.rightMargin: 5
                                    text: I18n.t(textCard.modelData.name)
                                    color: Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontMicro
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                }
                            }

                            Item {
                                id: textDragProxy
                                width: 1
                                height: 1
                                opacity: 0
                                Drag.active: textMouse.drag.active
                                Drag.source: textCard
                                Drag.dragType: Drag.Automatic
                                Drag.mimeData: ({ "text/plain": "veyra-text:"
                                                              + root.textPayload(textCard.modelData) })
                                Drag.hotSpot.x: textMouse.pressX
                                Drag.hotSpot.y: textMouse.pressY
                            }

                            MouseArea {
                                id: textMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                drag.target: textDragProxy
                                drag.threshold: 6
                                property bool dragStarted: false
                                property real pressX: 0
                                property real pressY: 0
                                onPressed: function(mouse) {
                                    dragStarted = false
                                    pressX = mouse.x
                                    pressY = mouse.y
                                }
                                onPositionChanged: function(mouse) {
                                    if (!dragStarted && drag.active)
                                        dragStarted = true
                                }
                                onClicked: {
                                    if (dragStarted) {
                                        dragStarted = false
                                        return
                                    }
                                    root.applyTextPreset(textCard.modelData)
                                }
                            }
                        }
                    }
                }
            }

            // Transitions ---------------------------------------------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: Theme.space2
                        spacing: Theme.space1

                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("Transition")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                        }

                        Repeater {
                            model: ["In", "Out", "Both"]

                            Rectangle {
                                id: sideChip
                                required property int index
                                required property string modelData

                                readonly property string key: index === 0 ? "in"
                                                          : index === 1 ? "out" : "both"
                                readonly property bool active: root.transitionSide === key

                                Layout.preferredWidth: sideLabel.implicitWidth + 14
                                Layout.preferredHeight: 24
                                radius: Theme.radiusPill
                                color: active ? Theme.accentSoft : Theme.surfaceAlt
                                border.width: 1
                                border.color: active ? Theme.accentBorder : Theme.border

                                Text {
                                    id: sideLabel
                                    anchors.centerIn: parent
                                    text: sideChip.modelData
                                    color: sideChip.active ? Theme.accentHover : Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    font.weight: sideChip.active ? Font.DemiBold : Font.Medium
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.transitionSide = sideChip.key
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: 3
                        Layout.bottomMargin: Theme.space2
                        text: I18n.t("Click a transition to place it on the selected clip.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    GridView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.bottomMargin: Theme.space2
                        clip: true
                        cellWidth: Math.max(120, Math.floor(width / 2))
                        cellHeight: 76
                        boundsBehavior: Flickable.StopAtBounds
                        model: root.transitions
                        ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: transitionCard
                            required property var modelData

                            width: GridView.view.cellWidth
                            height: GridView.view.cellHeight
                            color: "transparent"

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusMd
                                color: Theme.card
                                border.width: 1
                                border.color: transitionMouse.containsMouse ? Theme.accentBorder
                                                                            : Theme.border
                                clip: true

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width / 2
                                    color: Qt.alpha(Theme.accent, 0.32)
                                }

                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width / 2
                                    color: Qt.alpha(Theme.info, 0.24)
                                }

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 18
                                    height: 18
                                    radius: 9
                                    color: Qt.alpha(Theme.bgDeep, 0.82)
                                    border.width: 1
                                    border.color: Theme.borderStrong

                                    Icon {
                                        anchors.centerIn: parent
                                        name: "chevron-right"
                                        size: 10
                                        iconOpacity: 0.9
                                    }
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 4
                                    text: I18n.t(transitionCard.modelData.label)
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                }
                            }

                            Item {
                                id: transitionDragProxy
                                width: 1
                                height: 1
                                opacity: 0
                                Drag.active: transitionMouse.drag.active
                                Drag.source: transitionCard
                                Drag.dragType: Drag.Automatic
                                Drag.mimeData: ({ "text/plain": "veyra-transition:"
                                                              + transitionCard.modelData.id + "|"
                                                              + root.transitionSide })
                                Drag.hotSpot.x: transitionMouse.pressX
                                Drag.hotSpot.y: transitionMouse.pressY
                            }

                            MouseArea {
                                id: transitionMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                drag.target: transitionDragProxy
                                drag.threshold: 6
                                property bool dragStarted: false
                                property real pressX: 0
                                property real pressY: 0
                                onPressed: function(mouse) {
                                    dragStarted = false
                                    pressX = mouse.x
                                    pressY = mouse.y
                                }
                                onPositionChanged: function(mouse) {
                                    if (!dragStarted && drag.active)
                                        dragStarted = true
                                }
                                onClicked: {
                                    if (dragStarted) {
                                        dragStarted = false
                                        return
                                    }
                                    root.applyTransition(transitionCard.modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // Effects -------------------------------------------------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    Item {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.topMargin: Theme.space2
                        Layout.preferredHeight: Theme.controlHeight

                        SearchField {
                            anchors.fill: parent
                            placeholder: I18n.t("Search effects…")
                            onTextChanged: root.effectQuery = text
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.topMargin: Theme.space2
                        spacing: Theme.space1

                        Repeater {
                            model: root.effectCategories

                            Rectangle {
                                id: effectChip
                                required property int index
                                required property string modelData

                                readonly property bool active: root.effectCategory === index

                                Layout.fillWidth: true
                                Layout.preferredHeight: 25
                                radius: Theme.radiusPill
                                color: active ? Theme.accentSoft
                                              : effectChipMouse.containsMouse ? Theme.surfaceHover
                                                                              : Theme.surfaceAlt
                                border.width: 1
                                border.color: active ? Theme.accentBorder : Theme.border

                                Text {
                                    anchors.centerIn: parent
                                    width: parent.width - 6
                                    text: effectChip.modelData === "All"
                                          ? I18n.t("All")
                                          : I18n.t(effectChip.modelData.split(" ")[0])
                                    color: effectChip.active ? Theme.accentHover : Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    font.weight: effectChip.active ? Font.DemiBold : Font.Medium
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                MouseArea {
                                    id: effectChipMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.effectCategory = effectChip.index
                                }
                            }
                        }
                    }

                    GridView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.topMargin: Theme.space1
                        Layout.bottomMargin: Theme.space2
                        clip: true
                        cellWidth: Math.max(120, Math.floor(width / 2))
                        cellHeight: 86
                        boundsBehavior: Flickable.StopAtBounds
                        model: root.filteredEffects
                        ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: effectCard
                            required property var modelData

                            width: GridView.view.cellWidth
                            height: GridView.view.cellHeight
                            color: "transparent"

                            Item {
                                id: effectDragProxy
                                width: 1
                                height: 1
                                opacity: 0
                                Drag.active: effectMouse.drag.active
                                Drag.source: effectCard
                                Drag.dragType: Drag.Automatic
                                Drag.mimeData: ({ "text/plain": "veyra-effect:"
                                                              + effectCard.modelData.id })
                                Drag.hotSpot.x: effectMouse.pressX
                                Drag.hotSpot.y: effectMouse.pressY
                            }

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusMd
                                color: Theme.card
                                border.width: 1
                                border.color: effectMouse.containsMouse ? Theme.accentBorder
                                                                        : Theme.border
                                clip: true

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    height: 8
                                    color: root.categoryColor(effectCard.modelData.category)
                                    opacity: 0.85
                                }

                                Icon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.top: parent.top
                                    anchors.topMargin: 16
                                    name: "sparkles"
                                    size: 17
                                    iconOpacity: 0.75
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 7
                                    anchors.leftMargin: 5
                                    anchors.rightMargin: 5
                                    text: I18n.t(effectCard.modelData.name)
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontMicro
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                }
                            }

                            MouseArea {
                                id: effectMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                drag.target: effectDragProxy
                                drag.threshold: 6
                                property bool dragStarted: false
                                property real pressX: 0
                                property real pressY: 0
                                onPressed: function(mouse) {
                                    dragStarted = false
                                    pressX = mouse.x
                                    pressY = mouse.y
                                }
                                onPositionChanged: function(mouse) {
                                    if (!dragStarted && drag.active)
                                        dragStarted = true
                                }
                                onClicked: {
                                    if (dragStarted) {
                                        dragStarted = false
                                        return
                                    }
                                    root.addEffect(effectCard.modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // Filters -------------------------------------------------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: Theme.space2
                        text: I18n.t("Quick looks")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: 2
                        Layout.bottomMargin: Theme.space2
                        text: I18n.t("One-click colour and cinematic filters.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                    }

                    GridView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.bottomMargin: Theme.space2
                        clip: true
                        cellWidth: Math.max(120, Math.floor(width / 2))
                        cellHeight: 78
                        boundsBehavior: Flickable.StopAtBounds
                        model: root.filterItems
                        ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: filterCard
                            required property var modelData

                            width: GridView.view.cellWidth
                            height: GridView.view.cellHeight
                            color: "transparent"

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusMd
                                border.width: 1
                                border.color: filterMouse.containsMouse ? Theme.accentBorder
                                                                        : Theme.border
                                clip: true
                                gradient: Gradient {
                                    GradientStop {
                                        position: 0.0
                                        color: Qt.alpha(root.categoryColor(filterCard.modelData.category), 0.38)
                                    }
                                    GradientStop {
                                        position: 1.0
                                        color: Theme.card
                                    }
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 7
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    text: I18n.t(filterCard.modelData.name)
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontMicro
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }
                            }

                            Item {
                                id: filterDragProxy
                                width: 1
                                height: 1
                                opacity: 0
                                Drag.active: filterMouse.drag.active
                                Drag.source: filterCard
                                Drag.dragType: Drag.Automatic
                                Drag.mimeData: ({ "text/plain": "veyra-effect:"
                                                              + filterCard.modelData.id })
                                Drag.hotSpot.x: filterMouse.pressX
                                Drag.hotSpot.y: filterMouse.pressY
                            }

                            MouseArea {
                                id: filterMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                drag.target: filterDragProxy
                                drag.threshold: 6
                                property bool dragStarted: false
                                property real pressX: 0
                                property real pressY: 0
                                onPressed: function(mouse) {
                                    dragStarted = false
                                    pressX = mouse.x
                                    pressY = mouse.y
                                }
                                onPositionChanged: function(mouse) {
                                    if (!dragStarted && drag.active)
                                        dragStarted = true
                                }
                                onClicked: {
                                    if (dragStarted) {
                                        dragStarted = false
                                        return
                                    }
                                    root.addEffect(filterCard.modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // Templates -----------------------------------------------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: Theme.space2
                        text: I18n.t("Templates")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space3
                        Layout.rightMargin: Theme.space3
                        Layout.topMargin: 2
                        Layout.bottomMargin: Theme.space2
                        text: I18n.t("Reusable looks and animations. Applying replaces the clip's creative state.")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMicro
                        wrapMode: Text.WordWrap
                    }

                    GridView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: Theme.space2
                        Layout.rightMargin: Theme.space2
                        Layout.bottomMargin: Theme.space2
                        clip: true
                        cellWidth: Math.max(120, Math.floor(width / 2))
                        cellHeight: 82
                        boundsBehavior: Flickable.StopAtBounds
                        model: root.templateItems
                        ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: templateCard
                            required property var modelData

                            width: GridView.view.cellWidth
                            height: GridView.view.cellHeight
                            color: "transparent"

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusMd
                                color: Theme.card
                                border.width: 1
                                border.color: templateMouse.containsMouse ? Theme.accentBorder
                                                                          : Theme.border
                                clip: true

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    height: 4
                                    color: Theme.accent
                                    opacity: 0.7
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.topMargin: 16
                                    anchors.leftMargin: 7
                                    anchors.rightMargin: 7
                                    text: I18n.t(templateCard.modelData.name)
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSmall
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                Text {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 8
                                    anchors.leftMargin: 7
                                    anchors.rightMargin: 7
                                    text: I18n.t(templateCard.modelData.category)
                                    color: Theme.textMuted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    elide: Text.ElideRight
                                }
                            }

                            Item {
                                id: templateDragProxy
                                width: 1
                                height: 1
                                opacity: 0
                                Drag.active: templateMouse.drag.active
                                Drag.source: templateCard
                                Drag.dragType: Drag.Automatic
                                Drag.mimeData: ({ "text/plain": "veyra-template:"
                                                              + templateCard.modelData.id })
                                Drag.hotSpot.x: templateMouse.pressX
                                Drag.hotSpot.y: templateMouse.pressY
                            }

                            MouseArea {
                                id: templateMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                drag.target: templateDragProxy
                                drag.threshold: 6
                                property bool dragStarted: false
                                property real pressX: 0
                                property real pressY: 0
                                onPressed: function(mouse) {
                                    dragStarted = false
                                    pressX = mouse.x
                                    pressY = mouse.y
                                }
                                onPositionChanged: function(mouse) {
                                    if (!dragStarted && drag.active)
                                        dragStarted = true
                                }
                                onClicked: {
                                    if (dragStarted) {
                                        dragStarted = false
                                        return
                                    }
                                    root.applyTemplate(templateCard.modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ----------------------------------------------------------------------
    // Media context menu (same actions as the old bin)
    // ----------------------------------------------------------------------
    VMenu {
        id: contextMenu
        width: 224

        VMenuItem {
            text: I18n.t("Insert at playhead")
            iconName: "plus"
            onTriggered: {
                const result = App.insertMediaAtPlayhead(root.contextAssetId)
                if (!result.ok)
                    App.showToast(result.error || "The clip could not be added.", "warning")
            }
        }

        VMenuItem {
            text: I18n.t("Append to timeline")
            iconName: "timeline"
            onTriggered: {
                const result = App.appendMediaToTimeline(root.contextAssetId)
                if (!result.ok)
                    App.showToast(result.error || "The clip could not be added.", "warning")
            }
        }

        VMenuItem {
            text: I18n.t("Relink source…")
            iconName: "folder"
            onTriggered: relinkDialog.open()
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Reveal in Files")
            iconName: "reveal"
            onTriggered: App.revealInFileManager(root.contextFilePath)
        }

        VMenuItem {
            text: I18n.t("Remove from Project")
            iconName: "trash"
            destructive: true
            onTriggered: {
                if (App.removeMedia(root.contextAssetId))
                    root.mediaSelected("")
            }
        }
    }

    FileDialog {
        id: relinkDialog
        title: I18n.t("Relink media source")
        fileMode: FileDialog.OpenFile
        currentFolder: root.contextFilePath.length > 0
                       ? App.toUrl(root.contextFilePath.substring(0,
                                                                 root.contextFilePath.lastIndexOf("/")))
                       : App.defaultFolderUrl()
        nameFilters: [
            "All supported media (*.mp4 *.mov *.mkv *.webm *.avi *.m4v *.mpg *.mpeg *.mts *.m2ts *.3gp *.ogv *.flv *.wmv *.ts *.mp3 *.wav *.flac *.aac *.m4a *.ogg *.opus *.wma *.aiff *.aif *.alac *.oga *.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.avif *.heic *.heif *.gif)",
            "All files (*)"
        ]
        onAccepted: {
            const result = App.relinkMedia(root.contextAssetId, selectedFile)
            if (!result.ok)
                App.showToast(result.error || "The media could not be relinked.", "error")
        }
    }

    // Drop files anywhere on the library.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: Theme.accentFaint
        border.width: 1
        border.color: Theme.accent
        visible: root.dropActive
        z: 20

        Column {
            anchors.centerIn: parent
            spacing: Theme.space2

            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: "import"
                size: 28
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: I18n.t("Drop to import")
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSubtitle
                font.weight: Font.DemiBold
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: I18n.t("Video, audio and images")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }
        }
    }

    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]

        onEntered: root.dropActive = true
        onExited: root.dropActive = false
        onDropped: function(drop) {
            root.dropActive = false
            if (drop.hasUrls)
                root.mediaDropped(drop.urls)
        }
    }

    Connections {
        target: App

        function onProjectChanged() {
            searchField.text = ""
            root.mediaCategory = 0
        }

        function onMediaFilterChanged() {
            if (searchField.text !== App.mediaFilter)
                searchField.text = App.mediaFilter
        }

        function onMediaTypeFilterChanged() {
            const index = root.mediaCategoryKeys.indexOf(App.mediaTypeFilter)
            root.mediaCategory = index >= 0 ? index : 0
        }

        function onCreativeChanged() {
            root.creativeTick++
        }
    }
}
