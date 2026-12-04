import QtQuick
import "../theme"

Item {
    id: root

    property int size: 26

    implicitWidth: size
    implicitHeight: size

    Image {
        anchors.fill: parent
        source: "qrc:/icons/veyra-mark.svg"
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
        Accessible.ignored: true
    }
}
