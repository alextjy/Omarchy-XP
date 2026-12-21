import QtQuick
import "Artwork.js" as Artwork
import Quickshell
import Quickshell.Io
import qs.Commons

Item {
    id: places
    required property bool active
    signal openNetwork(bool settings)
    signal openBroadband()
    readonly property string explorer: Quickshell.env("HOME") + "/.local/state/omarchy/luna-files/luna-files"
    readonly property var favorites: watcher.snapshot.favorites ?? []
    readonly property var folderIcons: watcher.snapshot.folderIcons ?? {}
    readonly property var fileTypes: watcher.snapshot
    readonly property bool full: watcher.snapshot.full ?? false

    onActiveChanged: {
        if (active) {
            if (watcher.phase !== "stopping") watcher.phase = "watching"
        } else {
            watcher.phase = watcher.running ? "stopping" : "idle"
        }
    }

    function folderArtwork(path) {
        const name = path.slice(path.lastIndexOf("/") + 1).toLowerCase()
        const key = folderIcons[path] ?? folderIcons[name]
        return Artwork.source(typeof key === "string" ? key : "folder")
    }

    function open(path) {
        if (path === "computer:///") {
            if (!defaultManager.running) defaultManager.running = true
        } else if (path === "trash:///") {
            Util.execArgv([explorer, "--trash"])
        } else if (path === "network:///") {
            openNetwork(false)
        } else if (path === "broadband:///") {
            openBroadband()
        } else if (path.startsWith("/")) {
            Util.execArgv(["xdg-open", path])
        }
    }

    Process {
        id: defaultManager
        command: ["xdg-mime", "query", "default", "inode/directory"]
        stdout: StdioCollector {
            onStreamFinished: {
                if (text.trim() === "luna-files.desktop")
                    Util.execArgv([places.explorer, "--computer"])
                else
                    Util.execArgv(["xdg-open", Quickshell.env("HOME")])
            }
        }
    }

    Process {
        id: watcher
        property var snapshot: ({})
        property string phase: "idle"
        // Keep only the watcher offscreen. The receiver it starts needs the session display.
        command: [places.explorer, "-platform", "offscreen", "--watch-desktop"]
        running: phase === "watching"
        stdout: SplitParser {
            onRead: data => {
                if (watcher.phase !== "watching") return
                try {
                    watcher.snapshot = JSON.parse(data)
                } catch (error) {
                    console.warn("Luna desktop locations:", error)
                }
            }
        }
        // If the primary role returned while stopping, start a fresh watcher
        // immediately. Any unsolicited end of the stream needs a retry.
        onRunningChanged: if (!running) {
            if (!places.active) phase = "idle"
            else phase = phase === "stopping" ? "watching" : "retry"
        }
    }
    Timer {
        interval: 3000
        running: watcher.phase === "retry"
        onTriggered: watcher.phase = "watching"
    }
}
