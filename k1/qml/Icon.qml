import QtQuick
import "Tokens.js" as K1

Image {
    required property string name
    property QtObject metrics: Theme
    property int size: K1.pad
    width: metrics.space(size)
    height: width
    source: Icons.source(name, size)
    readonly property int pixels: Math.ceil(width * Screen.devicePixelRatio)
    sourceSize: Qt.size(pixels, pixels)
    fillMode: Image.PreserveAspectFit
    mipmap: true
    Accessible.ignored: true
}
