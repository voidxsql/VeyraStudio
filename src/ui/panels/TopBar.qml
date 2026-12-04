import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Veyra 1.0
import "../components"
import "../theme"

/// Concat-inspired title bar: brand and text menus on the left, a centred
/// project identity in the middle, and the actions that finish an edit on the
/// right. The same actions remain available from the application menu.
Rectangle {
    id: root

    signal newRequested()
    signal openRequested()
    signal saveRequested()
    signal saveAsRequested()
    signal importRequested()
    signal exportRequested()
    signal projectSettingsRequested()
    signal preferencesRequested()
    signal aboutRequested()
    signal quitRequested()
    signal recentRequested(string path)
    signal splitRequested()
    signal duplicateRequested()
    signal deleteRequested()
    signal rippleDeleteRequested()

    implicitHeight: Theme.topBarHeight
    color: Theme.surface

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.border
    }

    // ----------------------------------------------------------------------
    // Left: brand + menus
    // ----------------------------------------------------------------------
    RowLayout {
        anchors.left: parent.left
        anchors.leftMargin: Theme.space4
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space3

        Row {
            spacing: Theme.space2
            Layout.alignment: Qt.AlignVCenter

            AppLogo {
                size: 24
                anchors.verticalCenter: parent.verticalCenter
            }

            Row {
                spacing: 6
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    id: brandName
                    text: I18n.t("Veyra")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.2
                }

                Item {
                    width: studioMark.implicitWidth
                    height: brandName.height

                    Text {
                        id: studioMark
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 2
                        text: I18n.t("STUDIO")
                        color: Theme.accentHover
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                        font.weight: Font.Bold
                        font.letterSpacing: 1.8
                    }
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 20
            color: Theme.border
        }

        Row {
            spacing: 2
            Layout.alignment: Qt.AlignVCenter

            Repeater {
                model: [
                    { "label": "File" },
                    { "label": "Edit" },
                    { "label": "View" },
                    { "label": "Help" }
                ]

                Rectangle {
                    id: menuLabel
                    required property int index
                    required property var modelData

                    width: label.implicitWidth + Theme.space2 * 2
                    height: 30
                    radius: Theme.radiusSm
                    color: labelMouse.containsMouse ? Theme.surfaceHover : "transparent"

                    Text {
                        id: label
                        anchors.centerIn: parent
                        text: menuLabel.modelData.label
                        color: labelMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: labelMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (menuLabel.index === 0)
                                root.openMenu(fileMenu, menuLabel)
                            else if (menuLabel.index === 1)
                                root.openMenu(editMenu, menuLabel)
                            else if (menuLabel.index === 2)
                                root.openMenu(viewMenu, menuLabel)
                            else
                                root.openMenu(helpMenu, menuLabel)
                        }
                    }
                }
            }
        }
    }

    // ----------------------------------------------------------------------
    // Centre: project identity, like Concat's project + saved state
    // ----------------------------------------------------------------------
    Item {
        id: projectPill
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(340, root.width - 820)
        height: 34
        visible: width > 120

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusSm
            color: projectMouse.containsMouse ? Theme.surfaceHover : "transparent"
            border.width: 1
            border.color: projectMouse.containsMouse ? Theme.border : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.durFast } }
        }

        Row {
            anchors.centerIn: parent
            spacing: Theme.space2

            Icon {
                name: "project"
                size: 14
                iconOpacity: 0.58
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                width: Math.min(implicitWidth, projectPill.width - 118)
                text: App.project ? App.project.name : "Untitled Project"
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                font.weight: Font.Medium
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
            }

            Rectangle {
                width: 5
                height: 5
                radius: 2.5
                color: App.dirty ? Theme.warning : Theme.success
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                text: App.dirty ? I18n.t("unsaved") : I18n.t("saved")
                color: App.dirty ? Theme.warning : Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 10
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        MouseArea {
            id: projectMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.projectSettingsRequested()
        }

        HoverHandler { id: projectHover }

        ToolTip.visible: projectHover.hovered
        ToolTip.text: App.filePath.length > 0 ? App.filePath : "Project settings"
        ToolTip.delay: 700
    }

    // ----------------------------------------------------------------------
    // Right: finish actions
    // ----------------------------------------------------------------------
    RowLayout {
        anchors.right: parent.right
        anchors.rightMargin: Theme.space3
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space2

        VButton {
            text: I18n.t("Import")
            iconName: "import"
            variant: "secondary"
            compact: true
            tooltip: I18n.t("Import media (Ctrl+I)")
            onClicked: root.importRequested()
        }

        VButton {
            text: I18n.t("Export")
            iconName: "export"
            variant: "primary"
            compact: true
            tooltip: I18n.t("Export video (Ctrl+E)")
            enabled: App.timelineModel !== null && App.timelineModel.durationFrames > 0
            onClicked: root.exportRequested()
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 20
            color: Theme.border
        }

        VIconButton {
            iconName: "fullscreen"
            tooltip: I18n.t("Toggle full screen (F11)")
            onClicked: {
                const window = Window.window
                if (!window)
                    return
                window.visibility = window.visibility === Window.FullScreen
                        ? Window.Windowed : Window.FullScreen
            }
        }

        VIconButton {
            iconName: "save"
            tooltip: I18n.t("Save project (Ctrl+S)")
            onClicked: root.saveRequested()
        }

        VIconButton {
            id: menuButton
            iconName: "menu"
            tooltip: I18n.t("Application menu")
            onClicked: root.openMenu(appMenu, menuButton)
        }
    }

    function openMenu(menu, anchorItem) {
        const point = anchorItem.mapToItem(root, 0, anchorItem.height + 4)
        menu.x = Math.max(Theme.space2, Math.min(root.width - menu.width - Theme.space2, point.x))
        menu.y = point.y
        menu.open()
    }

    // ----------------------------------------------------------------------
    // Menus
    // ----------------------------------------------------------------------
    VMenu {
        id: fileMenu
        width: 250

        VMenuItem {
            text: I18n.t("New Project")
            iconName: "new"
            shortcutText: "Ctrl+N"
            onTriggered: root.newRequested()
        }
        VMenuItem {
            text: I18n.t("Open Project…")
            iconName: "open"
            shortcutText: "Ctrl+O"
            onTriggered: root.openRequested()
        }

        VMenu {
            id: recentMenu
            title: I18n.t("Open Recent")
            enabled: App.recentProjects.count > 0

            Repeater {
                model: App.recentProjects

                VMenuItem {
                    text: model.name
                    iconName: "project"
                    enabled: model.exists
                    onTriggered: root.recentRequested(model.path)
                }
            }

            VMenuSeparator {
                visible: App.recentProjects.count > 0
            }

            VMenuItem {
                text: I18n.t("Clear Recent Projects")
                enabled: App.recentProjects.count > 0
                onTriggered: App.recentProjects.clear()
            }
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Save")
            iconName: "save"
            shortcutText: "Ctrl+S"
            onTriggered: root.saveRequested()
        }
        VMenuItem {
            text: I18n.t("Save As…")
            iconName: "save"
            shortcutText: "Ctrl+Shift+S"
            onTriggered: root.saveAsRequested()
        }
        VMenuItem {
            text: I18n.t("Import Media…")
            iconName: "import"
            shortcutText: "Ctrl+I"
            onTriggered: root.importRequested()
        }
        VMenuItem {
            text: I18n.t("Export Video…")
            iconName: "export"
            shortcutText: "Ctrl+E"
            enabled: App.timelineModel !== null && App.timelineModel.durationFrames > 0
            onTriggered: root.exportRequested()
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Quit")
            iconName: "close"
            shortcutText: "Ctrl+Q"
            onTriggered: root.quitRequested()
        }
    }

    VMenu {
        id: editMenu
        width: 250

        VMenuItem {
            text: App.timelineModel && App.timelineModel.undoText.length > 0
                  ? "Undo " + App.timelineModel.undoText : "Undo"
            iconName: "undo"
            shortcutText: "Ctrl+Z"
            enabled: App.timelineModel !== null && App.timelineModel.canUndo
            onTriggered: App.timelineModel.undo()
        }
        VMenuItem {
            text: App.timelineModel && App.timelineModel.redoText.length > 0
                  ? "Redo " + App.timelineModel.redoText : "Redo"
            iconName: "redo"
            shortcutText: "Ctrl+Shift+Z"
            enabled: App.timelineModel !== null && App.timelineModel.canRedo
            onTriggered: App.timelineModel.redo()
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Split at Playhead")
            iconName: "scissors"
            shortcutText: "S"
            onTriggered: root.splitRequested()
        }
        VMenuItem {
            text: I18n.t("Duplicate")
            iconName: "copy"
            shortcutText: "Ctrl+D"
            onTriggered: root.duplicateRequested()
        }
        VMenuItem {
            text: I18n.t("Delete")
            iconName: "trash"
            shortcutText: "Del"
            destructive: true
            onTriggered: root.deleteRequested()
        }
        VMenuItem {
            text: I18n.t("Ripple Delete")
            iconName: "ripple-delete"
            shortcutText: "Shift+Del"
            destructive: true
            onTriggered: root.rippleDeleteRequested()
        }
    }

    VMenu {
        id: viewMenu
        width: 260

        VMenuItem {
            text: (App.settings.uiDensity === "compact" ? "✓  " : "     ") + "Compact density"
            iconName: "density"
            onTriggered: App.settings.uiDensity =
                         App.settings.uiDensity === "compact" ? "comfortable" : "compact"
        }
        VMenuItem {
            text: (App.settings.theme === "midnight" ? "✓  " : "     ") + "Midnight theme"
            iconName: "palette"
            onTriggered: App.settings.theme =
                         App.settings.theme === "midnight" ? "studio" : "midnight"
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Project Settings…")
            iconName: "sliders"
            shortcutText: "Ctrl+Alt+P"
            onTriggered: root.projectSettingsRequested()
        }
        VMenuItem {
            text: I18n.t("Preferences…")
            iconName: "settings"
            shortcutText: "Ctrl+,"
            onTriggered: root.preferencesRequested()
        }
    }

    VMenu {
        id: helpMenu
        width: 240

        VMenuItem {
            text: I18n.t("About Veyra Studio")
            iconName: "info"
            onTriggered: root.aboutRequested()
        }
    }

    VMenu {
        id: appMenu
        width: 270

        VMenuItem {
            text: I18n.t("New Project")
            iconName: "new"
            shortcutText: "Ctrl+N"
            onTriggered: root.newRequested()
        }
        VMenuItem {
            text: I18n.t("Open Project…")
            iconName: "open"
            shortcutText: "Ctrl+O"
            onTriggered: root.openRequested()
        }

        VMenu {
            title: I18n.t("Open Recent")
            enabled: App.recentProjects.count > 0

            Repeater {
                model: App.recentProjects

                VMenuItem {
                    text: model.name
                    iconName: "project"
                    enabled: model.exists
                    onTriggered: root.recentRequested(model.path)
                }
            }
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Save")
            iconName: "save"
            shortcutText: "Ctrl+S"
            onTriggered: root.saveRequested()
        }
        VMenuItem {
            text: I18n.t("Save As…")
            iconName: "save"
            shortcutText: "Ctrl+Shift+S"
            onTriggered: root.saveAsRequested()
        }
        VMenuItem {
            text: I18n.t("Export Video…")
            iconName: "export"
            shortcutText: "Ctrl+E"
            enabled: App.timelineModel !== null && App.timelineModel.durationFrames > 0
            onTriggered: root.exportRequested()
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("Project Settings…")
            iconName: "sliders"
            shortcutText: "Ctrl+Alt+P"
            onTriggered: root.projectSettingsRequested()
        }
        VMenuItem {
            text: I18n.t("Preferences…")
            iconName: "settings"
            shortcutText: "Ctrl+,"
            onTriggered: root.preferencesRequested()
        }

        VMenuSeparator {}

        VMenuItem {
            text: I18n.t("About Veyra Studio")
            iconName: "info"
            onTriggered: root.aboutRequested()
        }
        VMenuItem {
            text: I18n.t("Quit")
            iconName: "close"
            shortcutText: "Ctrl+Q"
            onTriggered: root.quitRequested()
        }
    }
}
