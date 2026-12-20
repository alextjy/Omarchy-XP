import QtQuick

Rectangle {
  id: boot
  color: "black"
  property bool fadeIn: true

  // The boot bitmap uses the original 640 x 480 VGA coordinates, including
  // the offset of the mark above the name. Keep the pixels square on wide screens.
  Image {
    id: artwork
    anchors.centerIn: parent
    source: "boot.png"
    smooth: false
    scale: Math.min(boot.width / width, boot.height / height)

    // Fade the VGA palette up once, before the first block enters.
    property real brightness: 12
    opacity: Math.floor(brightness) / 12

    NumberAnimation on brightness {
      running: boot.fadeIn
      from: 0
      to: 12
      duration: 12 * 15
    }

    // Fifteen positions, two steps for the tail to leave, one empty frame.
    Item {
      id: track
      x: 259
      y: 354
      width: 118
      height: 9
      clip: true
      visible: artwork.opacity === 1

      property real step: 0

      NumberAnimation on step {
        from: 0
        to: 18
        duration: 18 * 80
        loops: Animation.Infinite
        running: track.visible
      }

      Image {
        x: (Math.floor(track.step) - 2) * 8
        source: "blocks.png"
        smooth: false
      }
    }
  }
}
