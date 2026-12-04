import QtQuick
import QtQuick.Controls
import "../theme"

MenuSeparator {
    id: root

    leftPadding: Theme.space2
    rightPadding: Theme.space2
    topPadding: Theme.space1 + 1
    bottomPadding: Theme.space1 + 1
    implicitHeight: topPadding + bottomPadding + 1

    contentItem: Rectangle {
        implicitHeight: 1
        color: Theme.divider
    }
}
