import QtQuick
import "../../k1/qml/Tokens.js" as K1

Text {
    required property var api
    property int pixels: K1.small
    textFormat: Text.PlainText
    font.family: api.fontFamily
    font.pixelSize: api.dp(pixels)
    minimumPixelSize: api.dp(K1.minLabel)
    fontSizeMode: Text.HorizontalFit
    color: api.ink
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    elide: Text.ElideRight
    style: api.minimal ? Text.Raised : Text.Normal
    styleColor: Qt.alpha(K1.deepBlue, 0.58)
}
