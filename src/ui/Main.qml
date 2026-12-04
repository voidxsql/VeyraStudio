import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import Veyra 1.0
import "./components"
import "./dialogs"
import "./panels"
import "./theme"

ApplicationWindow {
    id: root

    property bool allowClose: false
    property string pendingAction: ""
    property string pendingPath: ""
    property bool saveAsContinuesPending: false
    property string selectedMediaId: ""
    property var selectedClipIds: []

    readonly property string selectedClipId: selectedClipIds.length > 0
                                             ? selectedClipIds[selectedClipIds.length - 1] : ""
    readonly property bool textFieldFocused: {
        const item = root.activeFocusItem
        return item instanceof TextInput || item instanceof TextEdit
    }
    readonly property bool activationKeyTargetFocused: {
        const item = root.activeFocusItem
        return item instanceof AbstractButton || item instanceof ComboBox
    }

    function setClipSelection(ids) {
        selectedClipIds = ids
        if (ids.length > 0)
            selectedMediaId = ""
    }

    function selectMedia(assetId) {
        selectedMediaId = assetId
        if (assetId.length > 0)
            selectedClipIds = []
    }

    function splitSelectedClips() {
        if (!App.timelineModel || selectedClipIds.length === 0)
            return
        const created = App.timelineModel.splitClips(selectedClipIds,
                                                     App.timelineModel.playheadFrame)
        if (created.length > 0)
            setClipSelection([created[created.length - 1]])
    }

    function deleteSelectedClips() {
        if (!App.timelineModel || selectedClipIds.length === 0)
            return
        if (App.timelineModel.removeClips(selectedClipIds))
            setClipSelection([])
    }

    function rippleDeleteSelectedClips() {
        if (!App.timelineModel || selectedClipIds.length === 0)
            return
        if (App.timelineModel.removeClipsRipple(selectedClipIds))
            setClipSelection([])
    }

    function clearPending() {
        pendingAction = ""
        pendingPath = ""
    }

    function performPending() {
        const action = pendingAction
        const path = pendingPath
        clearPending()

        if (action === "new") {
            newProjectDialog.open()
        } else if (action === "open") {
            openProjectDialog.open()
        } else if (action === "openRecent") {
            openProjectPath(path)
        } else if (action === "close") {
            allowClose = true
            Qt.quit()
        }
    }

    function openProjectPath(path) {
        const result = App.openProjectPath(path)
        if (!result.ok) {
            errorDialog.show("Could not open project",
                             result.error || "The project could not be opened.")
            return
        }
        selectedMediaId = ""
        selectedClipIds = []
    }

    function requestNewProject() {
        if (App.dirty) {
            pendingAction = "new"
            pendingPath = ""
            unsavedDialog.open()
        } else {
            newProjectDialog.open()
        }
    }

    function requestOpenProject() {
        if (App.dirty) {
            pendingAction = "open"
            pendingPath = ""
            unsavedDialog.open()
        } else {
            openProjectDialog.open()
        }
    }

    function requestOpenRecent(path) {
        if (App.dirty) {
            pendingAction = "openRecent"
            pendingPath = path
            unsavedDialog.open()
        } else {
            openProjectPath(path)
        }
    }

    function requestSaveProject() {
        saveProject(false)
    }

    function saveProject(continuePending) {
        const result = App.saveProject()
        if (result.ok) {
            if (continuePending)
                performPending()
            return
        }
        if (result.needsPath) {
            openSaveAs(continuePending)
            return
        }
        clearPending()
        errorDialog.show("Could not save project",
                         result.error || "The project could not be saved.")
    }

    function openSaveAs(continuePending) {
        saveAsContinuesPending = continuePending
        const projectName = App.project ? App.project.name : "Untitled Project"
        const target = App.filePath.length > 0
                ? App.filePath
                : App.suggestedProjectPath(projectName, App.settings.defaultProjectDirectory)
        saveAsDialog.currentFile = App.toUrl(target)
        saveAsDialog.open()
    }

    function requestImport() {
        importDialog.currentFolder = App.projectFolderUrl()
        importDialog.open()
    }

    function requestQuit() {
        if (App.dirty && App.settings.confirmBeforeClosing) {
            pendingAction = "close"
            pendingPath = ""
            unsavedDialog.open()
            return
        }
        allowClose = true
        Qt.quit()
    }

    width: Math.min(1440, Math.max(minimumWidth, Screen.desktopAvailableWidth - 48))
    height: Math.min(900, Math.max(minimumHeight, Screen.desktopAvailableHeight - 72))
    minimumWidth: 1024
    minimumHeight: 660
    visible: true
    color: Theme.bg
    title: App.windowTitle

    onClosing: function(close) {
        if (root.allowClose)
            return
        close.accepted = false
        root.requestQuit()
    }

    Component.onCompleted: {
        const result = App.restoreLastSessionIfRequested()
        if (result.attempted && result.ok === false && result.error)
            errorDialog.show("Could not reopen the last project", result.error)
        if (!App.settings.languageChosen)
            languageDialog.openForFirstRun()
    }

    Shortcut {
        sequence: "Ctrl+N"
        onActivated: root.requestNewProject()
    }

    Shortcut {
        sequence: "Ctrl+O"
        onActivated: root.requestOpenProject()
    }

    Shortcut {
        sequence: "Ctrl+S"
        onActivated: root.requestSaveProject()
    }

    Shortcut {
        sequence: "Ctrl+Shift+S"
        onActivated: root.openSaveAs(false)
    }

    Shortcut {
        sequence: "Ctrl+I"
        onActivated: root.requestImport()
    }

    Shortcut {
        sequence: "Ctrl+E"
        enabled: App.timelineModel !== null && App.timelineModel.durationFrames > 0
        onActivated: exportDialog.open()
    }

    Shortcut {
        sequence: "Space"
        enabled: !root.textFieldFocused && !root.activationKeyTargetFocused
                 && App.playback !== null
        onActivated: App.playback.toggle()
    }

    Shortcut {
        sequence: "Delete"
        enabled: !root.textFieldFocused
        onActivated: root.deleteSelectedClips()
    }

    Shortcut {
        sequence: "Shift+Delete"
        enabled: !root.textFieldFocused
        onActivated: root.rippleDeleteSelectedClips()
    }

    Shortcut {
        sequence: "Ctrl+Z"
        enabled: !root.textFieldFocused && App.timelineModel !== null
        onActivated: App.timelineModel.undo()
    }

    Shortcut {
        sequence: "Ctrl+Shift+Z"
        enabled: !root.textFieldFocused && App.timelineModel !== null
        onActivated: App.timelineModel.redo()
    }

    Shortcut {
        sequence: "S"
        enabled: !root.textFieldFocused
        onActivated: root.splitSelectedClips()
    }

    Shortcut {
        sequence: "Ctrl+D"
        enabled: !root.textFieldFocused
        onActivated: {
            if (App.timelineModel && root.selectedClipIds.length > 0) {
                const created = App.timelineModel.duplicateClips(root.selectedClipIds)
                if (created.length > 0)
                    root.setClipSelection(created)
            }
        }
    }

    Shortcut {
        sequence: "Home"
        enabled: !root.textFieldFocused && App.timelineModel !== null
        onActivated: App.timelineModel.playheadFrame = 0
    }

    Shortcut {
        sequence: "End"
        enabled: !root.textFieldFocused && App.timelineModel !== null
        onActivated: App.timelineModel.playheadFrame = App.timelineModel.durationFrames
    }

    Shortcut {
        sequence: "Left"
        enabled: !root.textFieldFocused && App.playback !== null
        onActivated: App.playback.step(-1)
    }

    Shortcut {
        sequence: "Right"
        enabled: !root.textFieldFocused && App.playback !== null
        onActivated: App.playback.step(1)
    }

    Shortcut {
        sequence: "Ctrl+Alt+P"
        onActivated: projectSettingsDialog.open()
    }

    Shortcut {
        sequence: "Ctrl+,"
        onActivated: preferencesDialog.open()
    }

    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: root.requestQuit()
    }

    Item {
        anchors.fill: parent

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            TopBar {
                id: topBar
                Layout.fillWidth: true
                onNewRequested: root.requestNewProject()
                onOpenRequested: root.requestOpenProject()
                onSaveRequested: root.requestSaveProject()
                onSaveAsRequested: root.openSaveAs(false)
                onImportRequested: root.requestImport()
                onExportRequested: exportDialog.open()
                onProjectSettingsRequested: projectSettingsDialog.open()
                onPreferencesRequested: preferencesDialog.open()
                onAboutRequested: aboutDialog.open()
                onQuitRequested: root.requestQuit()
                onRecentRequested: function(path) { root.requestOpenRecent(path) }
                onSplitRequested: root.splitSelectedClips()
                onDuplicateRequested: {
                    if (App.timelineModel && root.selectedClipIds.length > 0) {
                        const created = App.timelineModel.duplicateClips(root.selectedClipIds)
                        if (created.length > 0)
                            root.setClipSelection(created)
                    }
                }
                onDeleteRequested: root.deleteSelectedClips()
                onRippleDeleteRequested: root.rippleDeleteSelectedClips()
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                SplitView {
                    anchors.fill: parent
                    anchors.margins: Theme.space2
                    orientation: Qt.Vertical

                    handle: Rectangle {
                        implicitWidth: 1
                        implicitHeight: Theme.panelGap
                        color: "transparent"
                    }

                    SplitView {
                        id: upperSplit
                        orientation: Qt.Horizontal
                        SplitView.fillHeight: true
                        SplitView.minimumHeight: 250

                        handle: Rectangle {
                            implicitWidth: Theme.panelGap
                            implicitHeight: 1
                            color: "transparent"
                        }

                        LibraryPanel {
                            SplitView.preferredWidth: Theme.mediaPanelDefault
                            SplitView.minimumWidth: Theme.mediaPanelMin
                            SplitView.maximumWidth: 560
                            selectedId: root.selectedMediaId
                            selectedClipId: root.selectedClipId
                            onMediaSelected: function(assetId) {
                                root.selectMedia(assetId)
                            }
                            onImportRequested: root.requestImport()
                            onMusicRequested: musicDialog.open()
                            onCaptionsRequested: {
                                captionsDialog.clipId = root.selectedClipId
                                captionsDialog.open()
                            }
                            onMediaDropped: function(urls) {
                                App.importMedia(urls)
                            }
                        }

                        PreviewPanel {
                            SplitView.fillWidth: true
                            SplitView.minimumWidth: 320
                            selectedClipId: root.selectedClipId
                            onFullscreenRequested: previewFullscreen.active = true
                        }

                        InspectorPanel {
                            SplitView.preferredWidth: Theme.inspectorDefault
                            SplitView.minimumWidth: Theme.inspectorMin
                            SplitView.maximumWidth: 520
                            selectedMediaId: root.selectedMediaId
                            selectedClipId: root.selectedClipId
                            onProjectSettingsRequested: projectSettingsDialog.open()
                            onMediaRemoved: function(assetId) {
                                if (root.selectedMediaId === assetId)
                                    root.selectedMediaId = ""
                            }
                            onClipRemoved: function(clipId) {
                                root.setClipSelection([])
                            }
                            onSelectionRequested: function(ids) {
                                root.setClipSelection(ids)
                            }
                        }
                    }

                    TimelinePanel {
                        SplitView.preferredHeight: Theme.timelineDefault
                        SplitView.minimumHeight: Theme.timelineMin
                        SplitView.maximumHeight: 480
                        selectedClipIds: root.selectedClipIds
                        onSelectionChanged: function(ids) {
                            root.setClipSelection(ids)
                        }
                    }
                }
            }

            StatusBar {
                Layout.fillWidth: true
            }
        }

        Toast {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.statusBarHeight + Theme.space4
        }

        Connections {
            target: App

            function onToastRequested(message, kind) {
                toast.show(message, kind)
            }

            function onProjectChanged() {
                root.selectedMediaId = ""
                root.selectedClipIds = []
            }
        }
    }

    NewProjectDialog {
        id: newProjectDialog
        onCreated: root.selectedMediaId = ""
    }

    ProjectSettingsDialog {
        id: projectSettingsDialog
    }

    PreferencesDialog {
        id: preferencesDialog
    }

    LanguageDialog {
        id: languageDialog
    }

    ExportDialog {
        id: exportDialog
    }

    MusicDialog {
        id: musicDialog
    }

    CaptionsDialog {
        id: captionsDialog
    }

    PreviewFullscreen {
        id: previewFullscreen
    }

    AboutDialog {
        id: aboutDialog
    }

    UnsavedChangesDialog {
        id: unsavedDialog

        onSaveRequested: {
            unsavedDialog.close()
            root.saveProject(true)
        }

        onDiscardRequested: {
            unsavedDialog.close()
            root.performPending()
        }

        onCancelRequested: {
            unsavedDialog.close()
            root.clearPending()
        }
    }

    ErrorDialog {
        id: errorDialog
    }

    FileDialog {
        id: openProjectDialog
        title: I18n.t("Open project")
        fileMode: FileDialog.OpenFile
        currentFolder: App.defaultFolderUrl()
        nameFilters: [
            "Veyra projects (*.veyra)",
            "All files (*)"
        ]

        onAccepted: {
            const result = App.openProject(selectedFile)
            if (!result.ok) {
                errorDialog.show("Could not open project",
                                 result.error || "The project could not be opened.")
            } else {
                root.selectedMediaId = ""
            }
            root.clearPending()
        }

        onRejected: root.clearPending()
    }

    FileDialog {
        id: saveAsDialog
        title: I18n.t("Save project as")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "veyra"
        nameFilters: [
            "Veyra projects (*.veyra)"
        ]

        onAccepted: {
            const result = App.saveProjectAs(selectedFile)
            if (!result.ok) {
                root.saveAsContinuesPending = false
                root.clearPending()
                errorDialog.show("Could not save project",
                                 result.error || "The project could not be saved.")
                return
            }
            const continuePending = root.saveAsContinuesPending
            root.saveAsContinuesPending = false
            if (continuePending)
                root.performPending()
            else
                root.clearPending()
        }

        onRejected: {
            root.saveAsContinuesPending = false
            root.clearPending()
        }
    }

    FileDialog {
        id: importDialog
        title: I18n.t("Import media")
        fileMode: FileDialog.OpenFiles
        currentFolder: App.projectFolderUrl()
        nameFilters: [
            "Video files (*.mp4 *.mov *.mkv *.webm *.avi *.m4v *.mpg *.mpeg *.mts *.m2ts *.3gp *.ogv *.flv *.wmv *.ts)",
            "Audio files (*.mp3 *.wav *.flac *.aac *.m4a *.ogg *.opus *.wma *.aiff *.aif *.alac *.oga)",
            "Images (*.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.avif *.heic *.heif *.gif)",
            "All supported media (*.mp4 *.mov *.mkv *.webm *.avi *.m4v *.mpg *.mpeg *.mts *.m2ts *.3gp *.ogv *.flv *.wmv *.ts *.mp3 *.wav *.flac *.aac *.m4a *.ogg *.opus *.wma *.aiff *.aif *.alac *.oga *.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.avif *.heic *.heif *.gif)",
            "All files (*)"
        ]

        onAccepted: App.importMedia(selectedFiles)
    }
}
