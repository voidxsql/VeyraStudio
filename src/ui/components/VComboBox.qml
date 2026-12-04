import QtQuick
import QtQuick.Controls
import "../theme"

ComboBox {
    id: root

    implicitHeight: Theme.controlHeight
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    leftPadding: Theme.space3
    rightPadding: Theme.space8

    contentItem: Text {
        text: root.displayText
        color: root.enabled ? Theme.textPrimary : Theme.textDisabled
        font: root.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    indicator: Icon {
        x: root.width - width - Theme.space3
        y: (root.height - height) / 2
        name: "chevron-down"
        size: 14
        iconOpacity: root.enabled ? (root.hovered ? 0.9 : 0.6) : 0.35
    }

    background: Rectangle {
        radius: Theme.radiusSm
        color: root.enabled ? Theme.surfaceAlt : Theme.surface
        border.width: 1
        border.color: root.activeFocus ? Theme.accent
                                       : root.hovered ? Theme.borderStrong
                                                      : Theme.border
        Behavior on border.color { ColorAnimation { duration: Theme.durFast } }
    }

    popup: Popup {
        id: popup
        y: root.height + 6
        width: Math.max(root.width, 200)
        implicitHeight: Math.min(304, list.contentHeight + 10)
        padding: 5
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radiusMd
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ListView {
            id: list
            clip: true
            implicitHeight: contentHeight
            model: popup.visible ? root.delegateModel : null
            currentIndex: root.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: VScrollBar {
                policy: ScrollBar.AsNeeded
            }

            delegate: ItemDelegate {
                id: item
                width: list.width
                height: 30
                highlighted: root.highlightedIndex === index
                hoverEnabled: true

                contentItem: Text {
                    leftPadding: Theme.space2
                    rightPadding: Theme.space2
                    text: root.textRole.length > 0 && modelData !== undefined
                          && modelData[root.textRole] !== undefined
                          ? modelData[root.textRole] : modelData
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                background: Rectangle {
                    radius: Theme.radiusSm
                    color: item.highlighted || item.hovered ? Theme.surfaceHover : "transparent"
                }

                onClicked: {
                    root.currentIndex = index
                    root.activated(index)
                    root.popup.close()
                }
            }
        }
    }
}
