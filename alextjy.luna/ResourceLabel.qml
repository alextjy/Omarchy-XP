import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Text {
    textFormat: Text.PlainText
    font.family: Style.font.family
    font.pixelSize: Style.font.body
    color: K1.text
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
}
