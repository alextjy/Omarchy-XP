pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Services.UPower
import qs.Commons
import "wallpaper"
import "../k1/qml/Tokens.js" as K1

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
    // Omarchy can replace the image at the same path.
    readonly property int reloadVersion: background?.reloadVersion ?? 0
    onReloadVersionChanged: requestProbe()
    onSelectedChanged: requestProbe()
    function requestProbe() {
        // A new request supersedes both a running lookup and an unrevealed
        // result, even when the path returns to the previous selection.
        probe.phase = selected ? "queued" : "idle"
        if (background || !selected) path = ""
        if (probe.running) probe.restart()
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
        onFileChanged: wallpaper.requestProbe()
    }

    // Coalesce directory events. Discard stale results during rapid switches.
    Timer {
        id: probe
        interval: 30
        property string phase: "idle"
        running: phase === "queued" && !identify.running && !wallpaper.paused
        onTriggered: {
            phase = "identifying"
            identify.running = true
        }
    }
    CommandProcess {
        id: identify
        command: ["bash", decodeURIComponent(Qt.resolvedUrl("wallpaper/identify").toString().slice(7)),
                  wallpaper.selected]
        stdout: StdioCollector { waitForEnd: true }
        onCompleted: (code, crashed) => {
            if (probe.phase !== "identifying") return
            settle.next = code || crashed ? "" : stdout.text
            // Re-selecting the current photo can remap the shell's still.
            // Keep the running scene and its clock through that handoff.
            probe.phase = settle.next ? "settling" : "idle"
            if (wallpaper.path !== settle.next) wallpaper.path = ""
        }
    }

    // A completed lookup can wait for visibility without running again.
    // Only the link fallback needs to wait for the shell's reveal.
    Timer {
        id: settle
        property string next
        interval: wallpaper.background ? 0 : 1200
        running: probe.phase === "settling" && !wallpaper.paused
        onTriggered: {
            probe.phase = "idle"
            wallpaper.path = next
            if (!wallpaper.background) wallpaper.selectionSettled(next)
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
            NumberAnimation {
                duration: Style.duration(K1.localMs)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: K1.closeCurve.concat([1, 1])
            }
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
                imageUrl: wallpaper.stillPath ? Util.fileUrl(wallpaper.stillPath) + (wallpaper.reloadVersion
                    ? "?v=" + wallpaper.reloadVersion : "") : ""
                decodeSize: parent.pixelWidth > 3840 || parent.pixelHeight > 2160
                    ? Qt.size(3840, 2160) : Qt.size(parent.pixelWidth, parent.pixelHeight)
                playing: wallpaper.animate && !wallpaper.paused
                onBattery: wallpaper.onBattery
            }
        }
    }
}
