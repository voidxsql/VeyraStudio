import QtQuick
import QtQuick.Controls
import "../theme"

Menu {
    id: root

    width: 272
    padding: 6
    overlap: -4
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSmall

    background: Rectangle {
        color: Theme.surfaceRaised
        radius: Theme.radiusMd
        border.width: 1
        border.color: Theme.borderStrong
    }
}
