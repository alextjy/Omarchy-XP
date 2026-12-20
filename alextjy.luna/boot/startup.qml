import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland

// Continue the boot screen until Omarchy has a desktop and a wallpaper.
ShellRoot {
  Variants {
    model: Quickshell.screens

    PanelWindow {
      required property var modelData
      screen: modelData
      anchors { top: true; bottom: true; left: true; right: true }
      color: "black"
      exclusionMode: ExclusionMode.Ignore
      WlrLayershell.layer: WlrLayer.Overlay
      WlrLayershell.namespace: "omarchy-background"
      WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
      Component.onCompleted: {
        if ("cursorShape" in WlrLayershell) WlrLayershell.cursorShape = Qt.BlankCursor
      }

      LunaBoot {
        anchors.fill: parent
        fadeIn: false
      }

      MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: Qt.BlankCursor
      }
    }
  }

  SocketServer {
    active: true
    path: Quickshell.env("XDG_RUNTIME_DIR") + "/hypr/" + Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE") + "/startup-cover.sock"
    handler: Socket {
      parser: SplitParser {
        onRead: data => {
          if (data === "reveal") Qt.quit()
        }
      }
    }
  }

  Timer {
    running: true
    interval: 10000
    onTriggered: Qt.quit()
  }
}
