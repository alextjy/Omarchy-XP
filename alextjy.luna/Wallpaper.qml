pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Services.UPower
import qs.Commons
import "wallpaper"

Item {
    id: wallpaper
    required property var output
    required property bool covered
    required property var preferences
    property var background: null
    property string stillDirectory: ""
    readonly property bool onBattery: UPower.onBattery
    readonly property real charge: UPower.displayDevice?.isPresent ? UPower.displayDevice.percentage : 0
    readonly property bool animate: preferences.animateWallpaper(onBattery, charge)
    readonly property var monitor: output ? Hyprland.monitorFor(output) : null
    readonly property var workspace: monitor?.activeWorkspace ?? null
    readonly property bool paused: covered || !visible || tiled || !!workspace?.hasFullscreen
        || monitor?.lastIpcObject?.dpmsStatus === false
    // On Luna's tiled workspaces only the narrow gaps show the wallpaper.
    readonly property bool tiled: workspace?.toplevels.values.some(window =>
        window.lastIpcObject?.floating === false && !window.lastIpcObject.hidden) ?? false
    readonly property string directory: Quickshell.env("HOME") + "/.local/state/omarchy/current"
    readonly property bool capable: !Style.reduceMotion &&
        (GraphicsInfo.api === GraphicsInfo.OpenGL || GraphicsInfo.api === GraphicsInfo.Vulkan)
    readonly property bool tracking: capable && (animate || sceneLoader.opacity > 0 || !!stillDirectory)
    // During the reveal the shell draws a snapshot over its outgoing image.
    // Wait for the new base image to have actually reached the display.
    readonly property string selected: {
        if (!tracking) return ""
        if (!background) return directory + "/background"
        if (background.suspended || background.incomingBackground || !background.ready) return ""
        return background.displayedBackground
    }
    onSelectedChanged: {
        path = ""
        settle.stop()
        if (selected) probe.restart()
    }
    property string path: ""
    readonly property string sceneName: path.slice(path.lastIndexOf("/") + 4, -5)
    readonly property string stillPath: path && stillDirectory
        ? stillDirectory + path.slice(path.lastIndexOf("/")) : path
    signal selectionSettled(string photo)

    // With the stock tray removed the service isn't exposed to the widget.
    // Watch the directory since a switch atomically replaces the link.
    FileView {
        path: wallpaper.directory
        preload: false
        printErrors: false
        watchChanges: wallpaper.tracking && !wallpaper.background
        onFileChanged: probe.restart()
    }

    // Coalesce directory events. Discard stale results during rapid switches.
    Timer {
        id: probe
        interval: 30
        running: !!wallpaper.selected
        onTriggered: {
            if (identify.running) restart()
            else if (wallpaper.selected) identify.running = true
        }
    }
    Process {
        id: identify
        command: ["bash", decodeURIComponent(Qt.resolvedUrl("wallpaper/identify").toString().slice(7)),
                  wallpaper.selected]
        stdout: StdioCollector {
            onStreamFinished: {
                if (probe.running || !wallpaper.selected) return
                if (wallpaper.background) {
                    wallpaper.path = text
                    return
                }
                // Re-selecting the current photo can remap the shell's still.
                // Keep the running scene and its clock through that handoff.
                if (wallpaper.path !== text) wallpaper.path = ""
                settle.stop()
                settle.next = text
                if (text) settle.start()
            }
        }
    }

    // Allow time for the reveal when only the link is available.
    Timer {
        id: settle
        property string next
        interval: 1200
        onTriggered: {
            if (probe.running || identify.running || !wallpaper.selected) return
            wallpaper.path = next
            wallpaper.selectionSettled(next)
        }
    }

    Loader {
        id: sceneLoader
        anchors.fill: parent
        // Return to the shell's still and release all scene textures on low
        // charge. Composite the scene as one layer only during the handoff.
        opacity: wallpaper.animate ? 1 : 0
        Behavior on opacity {
            enabled: !wallpaper.paused && !wallpaper.animate
            NumberAnimation { duration: Style.duration(240); easing.type: Easing.OutCubic }
        }
        layer.enabled: opacity > 0 && opacity < 1
        active: opacity > 0 && wallpaper.capable && wallpaper.path !== "" && !!wallpaper.output
        sourceComponent: Item {
            readonly property var screen: wallpaper.output
            readonly property real ratio: screen.devicePixelRatio
            readonly property int pixelWidth: Math.ceil(screen.width * ratio)
            readonly property int pixelHeight: Math.ceil(screen.height * ratio)

            Scene {
                width: parent.screen.width
                height: parent.screen.height
                name: wallpaper.sceneName
                imageUrl: wallpaper.stillPath ? Util.fileUrl(wallpaper.stillPath) + (wallpaper.background?.reloadVersion
                    ? "?v=" + wallpaper.background.reloadVersion : "") : ""
                decodeSize: parent.pixelWidth > 3840 || parent.pixelHeight > 2160
                    ? Qt.size(3840, 2160) : Qt.size(parent.pixelWidth, parent.pixelHeight)
                playing: wallpaper.animate && !wallpaper.paused
                onBattery: wallpaper.onBattery
            }
        }
    }
}
