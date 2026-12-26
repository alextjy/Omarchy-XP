import QtQuick
import "Tokens.js" as K1

BorderImage {
    property bool captionActive: Window.active
    readonly property color captionColor: captionActive ? K1.paper : K1.captionInactive
    readonly property int captionStyle: captionActive ? Text.Raised : Text.Normal
    source: Qt.resolvedUrl(captionActive ? "../controls/dialog.png" : "../controls/dialog-inactive.png")
    // Include a row of the client fill on each side of the stretch region.
    border { left: 28; right: 35; top: 30; bottom: 6 }
    smooth: false
}
