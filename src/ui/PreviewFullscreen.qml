import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Veyra 1.0
import "./components"
import "./theme"

/// A real full-screen video surface. It is a separate Window so the editor
/// layout is untouched, the title bar disappears, and playback keeps running
/// from the same preview source.
Window {
    id: root

    property bool active: false

    visible: active
    color: "#000000"
    title: App.project ? App.project.name : "Veyra Studio"
    flags: Qt.Window
    onClosing: root.active = false

    readonly property int durationFrames: App.playback ? App.playback.durationFrames : 0
    readonly property int positionFrame: App.playback ? App.playback.positionFrame : 0
    readonly property bool playing: App.playback ? App.playback.playing : false

    property bool controlsVisible: true

    function showControls() {
        controlsVisible = true
        if (active)
            hideTimer.restart()
    }

    onActiveChanged: {
        if (active) {
            visibility = Window.FullScreen
            requestActivate()
            controlsVisible = true
            hideTimer.restart()
        } else {
            hideTimer.stop()
        }
    }

    Timer {
        id: hideTimer
        interval: 2600
        onTriggered: root.controlsVisible = false
    }

    Image {
        anchors.fill: parent
        source: App.previewSource
        fillMode: Image.PreserveAspectFit
        smooth: true
        asynchronous: false
        cache: false
    }

    // Background click surface: click toggles playback, double-click leaves
    // full screen. Controls are declared later, so they sit above it.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: root.showControls()
        onClicked: if (App.playback) App.playback.toggle()
        onDoubleClicked: root.active = false
    }

    // Top bar: title, timecode, close.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 68
        opacity: root.controlsVisible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        gradient: Gradient {
            GradientStop { position: 0.0; color: "#CC000000" }
            GradientStop { position: 1.0; color: "#00000000" }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 24
            anchors.rightMargin: 20
            spacing: Theme.space3

            Text {
                text: App.project ? App.project.name : "Veyra Studio"
                color: "#FFFFFF"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSubtitle
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.maximumWidth: 520
            }

            Item { Layout.fillWidth: true }

            Text {
                text: App.timelineModel ? App.timelineModel.timecode(root.positionFrame) : ""
                color: "#D8D5E2"
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontSmall
                textFormat: Text.PlainText
            }

            VIconButton {
                compact: true
                iconName: "close"
                iconSize: 17
                iconColor: "#FFFFFF"
                tooltip: I18n.t("Exit full screen (Esc)")
                onClicked: root.active = false
            }
        }
    }

    // Bottom bar: scrub, transport, output volume, exit.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 104
        opacity: root.controlsVisible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 1.0; color: "#DD000000" }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            anchors.topMargin: 8
            anchors.bottomMargin: 16
            spacing: Theme.space2

            Slider {
                id: seekSlider
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, root.durationFrames - 1)
                value: root.positionFrame
                onMoved: if (App.timelineModel)
                              App.timelineModel.playheadFrame = Math.round(value)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space2

                VIconButton {
                    compact: true
                    iconName: "skip-back"
                    iconSize: 16
                    iconColor: "#FFFFFF"
                    tooltip: I18n.t("Go to start (Home)")
                    enabled: root.durationFrames > 0
                    onClicked: if (App.timelineModel) App.timelineModel.playheadFrame = 0
                }

                VIconButton {
                    compact: true
                    iconName: "chevron-right"
                    iconSize: 15
                    rotation: 180
                    iconColor: "#FFFFFF"
                    tooltip: I18n.t("Previous frame (Left)")
                    enabled: App.playback !== null
                    onClicked: if (App.playback) App.playback.step(-1)
                }

                Rectangle {
                    width: 40
                    height: 40
                    radius: 20
                    color: playMouse.pressed ? Theme.accentPressed
                                            : playMouse.containsMouse ? Theme.accentHover
                                                                      : Theme.accent

                    Icon {
                        anchors.centerIn: parent
                        name: root.playing ? "pause" : "play"
                        size: 17
                        color: "#FFFFFF"
                        iconOpacity: 0.96
                    }

                    MouseArea {
                        id: playMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: if (App.playback) App.playback.toggle()
                    }
                }

                VIconButton {
                    compact: true
                    iconName: "chevron-right"
                    iconSize: 15
                    iconColor: "#FFFFFF"
                    tooltip: I18n.t("Next frame (Right)")
                    enabled: App.playback !== null
                    onClicked: if (App.playback) App.playback.step(1)
                }

                VIconButton {
                    compact: true
                    iconName: "skip-forward"
                    iconSize: 16
                    iconColor: "#FFFFFF"
                    tooltip: I18n.t("Go to end")
                    enabled: root.durationFrames > 0
                    onClicked: if (App.timelineModel)
                                   App.timelineModel.playheadFrame =
                                       Math.max(0, root.durationFrames - 1)
                }

                Text {
                    text: App.timelineModel ? App.timelineModel.timecode(root.positionFrame) : ""
                    color: "#FFFFFF"
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontSmall
                    textFormat: Text.PlainText
                }

                Text {
                    text: App.timelineModel
                          ? "/ " + App.timelineModel.timecode(root.durationFrames) : ""
                    color: "#B9B4C8"
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    textFormat: Text.PlainText
                }

                Item { Layout.fillWidth: true }

                Icon {
                    name: App.playback && App.playback.masterVolume <= 0.001
                          ? "mute" : "volume"
                    size: 16
                    color: "#FFFFFF"
                    iconOpacity: 0.85
                }

                Slider {
                    id: volumeSlider
                    Layout.preferredWidth: 120
                    from: 0
                    to: 1.5
                    stepSize: 0.01
                    value: App.playback ? App.playback.masterVolume : 1
                    onMoved: if (App.playback) App.playback.masterVolume = value
                }

                Text {
                    Layout.preferredWidth: 36
                    text: Math.round((App.playback ? App.playback.masterVolume : 1) * 100) + "%"
                    color: "#D8D5E2"
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontMicro
                    horizontalAlignment: Text.AlignRight
                }

                VIconButton {
                    compact: true
                    iconName: "fullscreen"
                    iconSize: 16
                    iconColor: "#FFFFFF"
                    tooltip: I18n.t("Exit full screen (Esc)")
                    onClicked: root.active = false
                }
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        onActivated: root.active = false
    }

    Shortcut {
        sequence: "F11"
        onActivated: root.active = false
    }

    Shortcut {
        sequence: "Space"
        onActivated: if (App.playback) App.playback.toggle()
    }

    Shortcut {
        sequence: "Left"
        onActivated: if (App.playback) App.playback.step(-1)
    }

    Shortcut {
        sequence: "Right"
        onActivated: if (App.playback) App.playback.step(1)
    }
}
