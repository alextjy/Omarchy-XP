pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Wayland
import "Luna"

ShellRoot {
    LunaPreferences {
        id: settings
        strings: null
        path: Quickshell.env("HOME") + "/.config/omarchy/luna-settings.json"
    }

    FileView {
        path: "/tmp/stop"
        watchChanges: true
        onFileChanged: Qt.quit()
    }

    // The installed desktop draws its own animation above the background
    // when it recognises a numbered original. Hand it the remastered still
    // while this checkout owns the animation. Only the in-memory
    // background changes. The picker continues to own the selection on disk.
    Process {
        id: still
        property string pending: ""
        function show(path) {
            pending = path
            if (running || !path) return
            pending = ""
            command = ["bash", "/tmp/desktop", "still", path]
            running = true
        }
        onExited: code => {
            if (code !== 0) console.warn("Could not hand off the desktop background", code)
            if (pending) Qt.callLater(() => show(pending))
        }
    }

    // A shell plugin reload can put a fresh still above this surface.
    // Recreate the background once after the outputs have settled.
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "openlayer" && event.data === "omarchy-background")
                remap.restart()
        }
    }
    Timer { id: remap; interval: 180 }

    Variants {
        model: remap.running ? [] : Quickshell.screens

        PanelWindow {
            id: layer
            required property var modelData
            screen: modelData
            color: "transparent"
            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore
            WlrLayershell.namespace: "luna-wallpaper"
            WlrLayershell.layer: WlrLayer.Background
            WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
            mask: Region {}

            Wallpaper {
                anchors.fill: parent
                preferences: settings
                output: layer.modelData
                covered: false
                stillDirectory: Quickshell.env("LUNA_STILLS")
                onSelectionSettled: photo => {
                    if (layer.modelData === Quickshell.screens[0])
                        still.show(photo)
                }
            }
        }
    }
}
