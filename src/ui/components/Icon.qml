import QtQuick
import QtQuick.Effects
import "../theme"

Item {
    id: root

    property string name: ""
    property int size: 18
    property real iconOpacity: 1.0
    /// Tint applied to the monochrome icon. Defaults to a tone that stays
    /// readable on the current neutral surface, so light themes get dark icons
    /// instead of the white strokes baked into the SVG assets.
    property color color: Theme.iconColor

    implicitWidth: size
    implicitHeight: size

    Image {
        id: iconImage
        anchors.fill: parent
        source: root.name.length > 0 ? "qrc:/icons/" + root.name + ".svg" : ""
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
        visible: false
        Accessible.ignored: true
    }

    MultiEffect {
        anchors.fill: parent
        source: iconImage
        visible: iconImage.status === Image.Ready
        opacity: root.iconOpacity
        colorization: 1.0
        colorizationColor: root.color
    }
}
