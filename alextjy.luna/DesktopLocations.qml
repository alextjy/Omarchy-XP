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
    property var favorites: []
    property var folderIcons: ({})
    property var archiveExtensions: []
    property var volumeExtensions: []
    property var ageExtensions: []
    property var vaultMarkers: []
    property bool full: false

    // On login the active theme can already be staged. The session bus
    // keeps one receiver even when the theme hook runs at the same time.
    onActiveChanged: if (active) Util.execArgv([explorer, "--background"])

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
        command: ["env", "QT_QPA_PLATFORM=offscreen", places.explorer, "--watch-desktop"]
        running: places.active
        stdout: SplitParser {
            onRead: data => {
                try {
                    const next = JSON.parse(data)
                    places.favorites = next.favorites
                    places.folderIcons = next.folderIcons ?? {}
                    places.archiveExtensions = next.archiveExtensions ?? []
                    places.volumeExtensions = next.volumeExtensions ?? []
                    places.ageExtensions = next.ageExtensions ?? []
                    places.vaultMarkers = next.vaultMarkers ?? []
                    places.full = next.full
                } catch (error) {
                    console.warn("Luna desktop locations:", error)
                }
            }
        }
        onExited: (code, status) => {
            if (places.active && (code || status)) retry.restart()
        }
    }
    Timer { id: retry; interval: 3000; onTriggered: if (places.active) watcher.running = true }
}
