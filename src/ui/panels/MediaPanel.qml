import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

Rectangle {
    id: root

    property string selectedId: ""
    property bool dropActive: false
    property string contextAssetId: ""
    property string contextFilePath: ""
    property string contextMediaType: ""

    signal mediaSelected(string assetId)
    signal importRequested()
    signal mediaDropped(var urls)

    radius: Theme.radiusLg
    color: Theme.surface
    border.width: 1
    border.color: Theme.border
    clip: true

    function iconForType(type) {
        switch (type) {
        case "video": return "video"
        case "audio": return "audio"
        case "image": return "image"
        default: return "file"
        }
    }

    function openContext(item, assetId, filePath, mediaType) {
        contextAssetId = assetId
        contextFilePath = filePath
        contextMediaType = mediaType
        const point = item.mapToItem(root, 0, item.height)
        contextMenu.x = Math.max(Theme.space2, Math.min(root.width - contextMenu.width - Theme.space2, point.x + 20))
        contextMenu.y = Math.max(56, Math.min(root.height - 96, point.y - 4))
        contextMenu.open()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            title: I18n.t("Media")
            Layout.fillWidth: true

            Badge {
                visible: App.mediaCount > 0
                text: App.filteredMediaCount === App.mediaCount
                      ? App.mediaCount
                      : App.filteredMediaCount + " / " + App.mediaCount
                tone: App.mediaFilter.length > 0 ? "accent" : "neutral"
            }

            VIconButton {
                compact: true
                iconName: "import"
                iconSize: 15
                tooltip: I18n.t("Import media (Ctrl+I)")
                onClicked: root.importRequested()
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space3
            Layout.rightMargin: Theme.space3
            Layout.topMargin: Theme.space2
            Layout.preferredHeight: Theme.controlHeight
            visible: App.mediaCount > 0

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

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: Theme.space1

            ListView {
                id: mediaList
                anchors.fill: parent
                anchors.topMargin: Theme.space1
                anchors.bottomMargin: Theme.space2
                clip: true
                spacing: 0
                topMargin: 2
                bottomMargin: 2
                boundsBehavior: Flickable.StopAtBounds
                model: App.mediaModel
                visible: App.mediaCount > 0 && App.filteredMediaCount > 0
                ScrollBar.vertical: VScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                delegate: Item {
                    id: delegate

                    Drag.active: dragHandler.active
                    Drag.source: delegate
                    Drag.dragType: Drag.Internal
                    Drag.mimeData: ({ "text/plain": "veyra-asset:" + model.assetId })
                    Drag.hotSpot.x: 20
                    Drag.hotSpot.y: 20

                    DragHandler {
                        id: dragHandler
                        target: null
                        acceptedButtons: Qt.LeftButton
                    }

                    readonly property bool isSelected: model.assetId === root.selectedId
                    readonly property bool isHovered: hoverArea.containsMouse || moreButton.hovered

                    width: ListView.view.width
                    height: 64

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: Theme.space1
                        radius: Theme.radiusMd
                        color: delegate.isSelected ? Theme.accentFaint
                                                   : delegate.isHovered ? Theme.surfaceHover
                                                                        : "transparent"
                        border.width: delegate.isSelected ? 1 : 0
                        border.color: Theme.accentBorder
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }

                    RowLayout {
                        anchors.fill: parent
                        z: 1
                        anchors.leftMargin: Theme.space2 + 2
                        anchors.rightMargin: Theme.space2
                        anchors.topMargin: Theme.space1 + 2
                        anchors.bottomMargin: Theme.space1 + 2
                        spacing: Theme.space2

                        Rectangle {
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 42
                            radius: Theme.radiusSm
                            color: Theme.surfaceAlt
                            border.width: 1
                            border.color: Theme.border
                            clip: true

                            Image {
                                id: mediaThumb
                                anchors.fill: parent
                                source: {
                                    App.mediaCacheRevision
                                    return model.mediaType === "audio" ? ""
                                           : App.thumbnailUrl(model.assetId)
                                }
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                visible: status === Image.Ready
                            }

                            Icon {
                                anchors.centerIn: parent
                                name: root.iconForType(model.mediaType)
                                size: 19
                                iconOpacity: 0.7
                                visible: mediaThumb.status !== Image.Ready
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: model.name
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                                font.weight: Font.Medium
                                elide: Text.ElideMiddle
                                textFormat: Text.PlainText
                            }

                            Text {
                                Layout.fillWidth: true
                                text: {
                                    if (!model.fileExists)
                                        return "Missing file"
                                    if (!model.metadataReady)
                                        return model.probeError.length > 0 ? "Metadata unavailable" : "Reading media…"
                                    let parts = [model.typeLabel]
                                    if (model.mediaType === "image")
                                        parts.push("Still")
                                    else if (model.durationLabel !== "—")
                                        parts.push(model.durationLabel)
                                    if ((model.mediaType === "video" || model.mediaType === "image")
                                            && model.resolutionLabel !== "—")
                                        parts.push(model.resolutionLabel)
                                    return parts.join(" · ")
                                }
                                color: !model.fileExists ? Theme.danger
                                                         : (!model.metadataReady || model.probeError.length > 0)
                                                           ? Theme.warning : Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontMicro
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                            }
                        }

                        VIconButton {
                            id: moreButton
                            Layout.alignment: Qt.AlignVCenter
                            visible: delegate.isHovered || delegate.isSelected
                            compact: true
                            iconName: "menu"
                            iconSize: 14
                            tooltip: I18n.t("Media actions")
                            onClicked: root.openContext(delegate, model.assetId, model.filePath, model.mediaType)
                        }
                    }

                    MouseArea {
                        id: hoverArea
                        anchors.fill: parent
                        anchors.rightMargin: moreButton.visible ? moreButton.width + Theme.space2 : 0
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            root.mediaSelected(model.assetId)
                            if (mouse.button === Qt.RightButton) {
                                root.openContext(delegate, model.assetId, model.filePath, model.mediaType)
                            }
                        }
                    }

                    HoverHandler {
                        id: delegateHover
                    }

                    ToolTip.visible: delegateHover.hovered
                    ToolTip.text: model.filePath + "\n" + model.typeLabel + " · " + model.fileSizeLabel
                    ToolTip.delay: 900
                }
            }

            EmptyState {
                anchors.fill: parent
                visible: App.mediaCount === 0
                icon: "media"
                title: I18n.t("No media yet")
                body: I18n.t("Import video, audio, or images to start building your edit. You can also drop files here.")
                actionText: I18n.t("Import media")
                actionIcon: "import"
                onActionClicked: root.importRequested()
            }

            EmptyState {
                anchors.fill: parent
                visible: App.mediaCount > 0 && App.filteredMediaCount === 0
                icon: "search"
                title: I18n.t("No matching media")
                body: I18n.t("No items match “") + App.mediaFilter + "”. Try a broader search."
                actionText: I18n.t("Clear search")
                actionIcon: "close"
                onActionClicked: App.setMediaFilter("")
            }
        }
    }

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
                       ? App.toUrl(root.contextFilePath.substring(0, root.contextFilePath.lastIndexOf("/")))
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
                text: I18n.t("Video, audio, and images")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMicro
            }
        }
    }

    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]

        onEntered: function(drag) {
            root.dropActive = true
        }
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
        }

        function onMediaFilterChanged() {
            if (searchField.text !== App.mediaFilter)
                searchField.text = App.mediaFilter
        }
    }
}
