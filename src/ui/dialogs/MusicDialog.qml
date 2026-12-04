import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Veyra 1.0
import "../components"
import "../theme"

/// A local music library: it scans the system music folder (or a folder the
/// user picks) and adds a track straight to the audio track at the playhead.
/// Nothing is streamed or bundled, so every entry is a real file on disk.
Dialog {
    id: root

    property var tracks: []
    property string query: ""
    property string statusText: ""

    readonly property var filteredTracks: {
        const out = []
        const needle = root.query.trim().toLowerCase()
        for (let i = 0; i < root.tracks.length; ++i) {
            const track = root.tracks[i]
            if (needle.length === 0
                    || track.name.toLowerCase().indexOf(needle) >= 0
                    || track.folder.toLowerCase().indexOf(needle) >= 0)
                out.push(track)
        }
        return out
    }

    function refresh() {
        tracks = App.musicLibrary()
        statusText = tracks.length === 0
                ? I18n.t("No audio files were found in this folder.")
                : ""
    }

    function addTrack(path) {
        const result = App.addMusicToTimeline(path)
        if (result && result.ok) {
            root.close()
        } else {
            root.statusText = result && result.error ? result.error
                                                     : I18n.t("The track could not be added.")
        }
    }

    width: 660
    height: 560
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay
    onOpened: root.refresh()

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
            title: I18n.t("Music library")
            subtitle: I18n.t("Royalty-free and local tracks from your music folder.")
            onCloseRequested: root.close()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space5
            Layout.bottomMargin: Theme.space3
            spacing: Theme.space2

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space2

                SearchField {
                    Layout.fillWidth: true
                    placeholder: I18n.t("Search your music…")
                    onTextChanged: root.query = text
                }

                VIconButton {
                    compact: true
                    iconName: "folder"
                    iconSize: 15
                    tooltip: I18n.t("Choose music folder")
                    onClicked: folderDialog.open()
                }

                VIconButton {
                    compact: true
                    iconName: "import"
                    iconSize: 15
                    tooltip: I18n.t("Add audio files")
                    onClicked: importDialog.open()
                }

                VIconButton {
                    compact: true
                    iconName: "undo"
                    iconSize: 15
                    tooltip: I18n.t("Refresh")
                    onClicked: root.refresh()
                }
            }

            Text {
                Layout.fillWidth: true
                text: App.settings.musicDirectory
                color: Theme.textMuted
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontMicro
                elide: Text.ElideMiddle
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: trackList
                anchors.fill: parent
                anchors.margins: Theme.space3
                clip: true
                spacing: Theme.space1
                model: root.filteredTracks
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: VScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    required property var modelData

                    width: ListView.view.width
                    height: 52
                    radius: Theme.radiusSm
                    color: trackMouse.containsMouse ? Theme.surfaceHover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space2
                        anchors.rightMargin: Theme.space2
                        spacing: Theme.space3

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: Theme.radiusSm
                            color: Theme.accentFaint
                            border.width: 1
                            border.color: Theme.accentBorder

                            Icon {
                                anchors.centerIn: parent
                                name: "audio"
                                size: 15
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.fileName + " · " + modelData.folder
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontMicro
                                elide: Text.ElideRight
                            }
                        }

                        VButton {
                            compact: true
                            variant: "primary"
                            text: I18n.t("Add")
                            iconName: "plus"
                            iconSize: 13
                            onClicked: root.addTrack(modelData.path)
                        }

                        VIconButton {
                            compact: true
                            iconName: "reveal"
                            iconSize: 14
                            tooltip: I18n.t("Show in folder")
                            onClicked: App.revealInFileManager(modelData.path)
                        }
                    }

                    MouseArea {
                        id: trackMouse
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
                visible: root.filteredTracks.length === 0

                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "audio"
                    size: 28
                    iconOpacity: 0.45
                }

                Text {
                    width: parent.width
                    text: root.statusText.length > 0 ? root.statusText
                                                     : I18n.t("No audio files match the search.")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }

                VButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    compact: true
                    variant: "secondary"
                    text: I18n.t("Choose music folder")
                    iconName: "folder"
                    onClicked: folderDialog.open()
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

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: root.filteredTracks.length + " " + I18n.t("tracks")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.statusText.length > 0 && root.filteredTracks.length > 0
                    text: root.statusText
                    color: Theme.danger
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontMicro
                    wrapMode: Text.WordWrap
                }
            }

            VButton {
                compact: true
                text: I18n.t("Close")
                onClicked: root.close()
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: I18n.t("Choose music folder")
        currentFolder: App.toUrl(App.settings.musicDirectory)

        onAccepted: {
            App.settings.musicDirectory = App.toLocalPath(selectedFolder)
            root.refresh()
        }
    }

    FileDialog {
        id: importDialog
        title: I18n.t("Add audio files")
        fileMode: FileDialog.OpenFiles
        nameFilters: [I18n.t("Audio files") + " (*.mp3 *.wav *.flac *.m4a *.aac *.ogg *.opus *.wma *.aiff *.aif)",
                      I18n.t("All files") + " (*)"]

        onAccepted: {
            for (let i = 0; i < selectedFiles.length; ++i)
                App.addMusicToTimeline(App.toLocalPath(selectedFiles[i]))
            root.refresh()
        }
    }
}
