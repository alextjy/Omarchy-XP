import QtQuick

Text {
    required property var api
    property int pixels: 14
    textFormat: Text.PlainText
    font.family: api.fontFamily
    font.pixelSize: api.dp(pixels)
    minimumPixelSize: api.dp(10)
    fontSizeMode: Text.HorizontalFit
    color: api.ink
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    elide: Text.ElideRight
    style: api.minimal ? Text.Raised : Text.Normal
    styleColor: "#95072854"
}
