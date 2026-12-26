pragma ComponentBehavior: Bound
import QtQuick
import "../../k1/qml/Tokens.js" as K1

Item {
    id: music
    required property var api
    readonly property var player: api.player
    readonly property bool playing: !!player?.isPlaying

    Rectangle {
        id: cover
        width: Math.min(parent.width * .28, parent.height * .6)
        height: width
        color: K1.blue
        radius: api.dp(5)
        WidgetText {
            anchors.fill: parent
            api: music.api
            text: "♫"
            font.pixelSize: height * .67
            color: K1.paper
        }
        Image {
            anchors.fill: parent
            source: music.player?.trackArtUrl?.toString().startsWith("file:") ? music.player.trackArtUrl : ""
            asynchronous: true
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
        }
    }
    Column {
        x: cover.width + music.api.dp(K1.gap)
        width: parent.width - x
        y: (cover.height - height) / 2
        WidgetText {
            api: music.api
            width: parent.width
            horizontalAlignment: Text.AlignLeft
            font.bold: true
            pixels: K1.title
            text: music.player?.trackTitle || music.player?.identity || api.t("idle")
        }
        WidgetText {
            api: music.api
            width: parent.width
            horizontalAlignment: Text.AlignLeft
            text: music.player?.trackArtist ?? ""
        }
    }
    Row {
        spacing: music.api.dp(K1.gap)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        component Control: WidgetButton {
            api: music.api
            width: Math.min(api.dp(74), (music.width - 2 * api.dp(K1.gap)) / 3)
        }
        Control {
            text: api.t("previous")
            enabled: !!music.player?.canGoPrevious
            onClicked: music.player.previous()
        }
        Control {
            text: api.t(music.playing ? "pause" : "play")
            enabled: music.playing ? !!music.player?.canPause : !!music.player?.canPlay
            onClicked: music.player.togglePlaying()
        }
        Control {
            text: api.t("next")
            enabled: !!music.player?.canGoNext
            onClicked: music.player.next()
        }
    }
}
