import QtQuick
import "../theme"

Text {
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontMicro
    font.weight: Font.DemiBold
    font.letterSpacing: 1.25
    color: Theme.textMuted
    verticalAlignment: Text.AlignVCenter
    textFormat: Text.PlainText
    elide: Text.ElideRight
}
