import QtQuick

BorderImage {
    property bool captionActive: Window.active
    readonly property color captionColor: captionActive ? "#ffffff" : "#d8e4f8"
    readonly property int captionStyle: captionActive ? Text.Raised : Text.Normal
    source: Qt.resolvedUrl(captionActive ? "art/dialog.png" : "art/dialog-inactive.png")
    // Include a row of the client fill on each side of the stretch region.
    border { left: 28; right: 35; top: 30; bottom: 6 }
    smooth: false
}
