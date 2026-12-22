pragma ComponentBehavior: Bound
import QtQuick
import Qt.labs.folderlistmodel
import Quickshell
import Quickshell.Io
import qs.Commons
import "Artwork.js" as Artwork

DropArea {
    id: files
    required property var strings
    required property string explorer
    required property var fileTypes
    onFileTypesChanged: if (ready) read()
    readonly property string directory: Quickshell.env("HOME") + "/Desktop"
    readonly property url desktopUrl: Util.fileUrl(directory)
    readonly property string helper: decodeURIComponent(Qt.resolvedUrl("desktop-files").toString().replace(/^(file|qs):\/\//, ""))
    property var items: []
    property var thumbnails: ({})
    property bool thumbnailsEnabled: visible
    onThumbnailsEnabledChanged: if (thumbnailsEnabled) Qt.callLater(nextBatch)
    property var clipboard: ({})
    readonly property var cutPaths: clipboard.cut ?? []
    property bool ready: false
    readonly property bool busy: operation.request !== null
    signal imported(var paths, point position, var sources)
    signal pasteShortcuts(var data, point position)
    signal renamed(string before, string after)

    function failed() {
        Util.execArgv(["omarchy-notification-send", "Luna", strings.t("fileError")])
    }

    function refresh() {
        let retained = null
        for (const key in thumbnails) {
            if (thumbnails[key]) continue
            if (!retained) retained = Object.assign({}, thumbnails)
            delete retained[key]
        }
        if (retained) thumbnails = retained
        if (!makeFolder.running) makeFolder.running = true
    }

    CommandProcess {
        id: makeFolder
        running: true
        command: ["mkdir", "-p", "--", files.directory]
        onCompleted: (code, crashed) => {
            if (code !== 0 || crashed) {
                files.failed()
                return
            }
            listing.folder = files.desktopUrl
            files.read()
        }
    }

    function read() {
        // FolderListModel initially enumerates the process working directory.
        if (listing.status !== FolderListModel.Ready || listing.folder.toString() !== desktopUrl.toString()) return
        const rows = []
        const retained = {}
        for (let i = 0; i < listing.count; i++) {
            const name = listing.get(i, "fileName")
            const path = listing.get(i, "filePath")
            const kind = Artwork.fileArt(name, listing.isFolder(i), fileTypes)
            const item = {key: "file:" + name, name, path, art: kind,
                size: listing.get(i, "fileSize"), modified: listing.get(i, "fileModified").getTime(),
                type: kind === "folder" ? "" : listing.get(i, "fileSuffix").toLowerCase()}
            if (kind === "image" || kind === "video") {
                item.mediaKey = JSON.stringify([path, listing.get(i, "fileModified"), listing.get(i, "fileSize")])
                if (item.mediaKey in thumbnails) retained[item.mediaKey] = thumbnails[item.mediaKey]
            }
            rows.push(item)
        }
        // Replacing an identical array would rebuild every icon on F5.
        if (rows.length !== items.length || rows.some((row, index) => {
            const old = items[index]
            return old.path !== row.path || old.art !== row.art
                || old.size !== row.size || old.modified !== row.modified
        })) {
            items = rows
            thumbnails = retained
        }
        ready = true
        Qt.callLater(nextBatch)
    }

    FolderListModel {
        id: listing
        showDirsFirst: true
        sortCaseSensitive: false
        onStatusChanged: Qt.callLater(files.read)
        onCountChanged: Qt.callLater(files.read)
        onDataChanged: Qt.callLater(files.read)
        onModelReset: Qt.callLater(files.read)
    }

    // Decode outside the shell in bounded batches. A replaced or renamed
    // file never inherits the result of an earlier request for its path.
    function nextBatch() {
        if (!thumbnailsEnabled || decoder.running) return
        const batch = items.filter(item => item.mediaKey && !(item.mediaKey in thumbnails)).slice(0, 16)
        if (!batch.length) return
        // Even a failed decoder counts as attempted until the next refresh.
        const pending = Object.assign({}, thumbnails)
        for (const item of batch) pending[item.mediaKey] = ""
        thumbnails = pending
        decoder.mediaKeys = new Map(batch.map(item => [item.path, item.mediaKey]))
        decoder.command = ["env", "QT_QPA_PLATFORM=offscreen", explorer,
            "--desktop-action", "thumbnails", "--"].concat(batch.map(item => item.path))
        decoder.running = true
    }

    Process {
        id: decoder
        property var mediaKeys
        stdout: StdioCollector { waitForEnd: true }
        onExited: (code, status) => {
            if (code || status) return
            const next = Object.assign({}, files.thumbnails)
            try {
                for (const line of stdout.text.split("\n")) {
                    if (!line) continue
                    const result = JSON.parse(line)
                    const key = mediaKeys.get(result.path)
                    // Refresh and directory changes revoke outstanding placeholders.
                    if (result.png && key in next) next[key] = "data:image/png;base64," + result.png
                }
            } catch (error) {
                return
            }
            files.thumbnails = next
        }
        onRunningChanged: if (!running) Qt.callLater(files.nextBatch)
    }

    function checkClipboard() {
        if (formats.phase !== "idle") {
            formats.phase = "superseded"
            return
        }
        formats.phase = "reading"
        formats.running = true
    }

    Connections {
        target: Quickshell
        function onClipboardTextChanged() {
            if (formats.phase !== "idle" || files.cutPaths.length
                    || files.clipboard.paste || files.clipboard.shortcuts?.length)
                files.checkClipboard()
        }
    }

    CommandProcess {
        id: formats
        property string phase: "idle"
        command: ["python3", "-B", files.helper, "clipboard"]
        stdout: StdioCollector { waitForEnd: true }
        onCompleted: (code, crashed) => {
            const superseded = phase === "superseded"
            phase = "idle"
            if (superseded) {
                files.checkClipboard()
                return
            }
            try {
                files.clipboard = code || crashed || !stdout.text ? {} : JSON.parse(stdout.text)
            } catch (error) {
                files.clipboard = {}
            }
        }
    }

    function transfer(action, paths, position = Qt.point(-1, -1)) {
        if (busy) {
            files.failed()
            return
        }
        operation.request = {action, position, paths}
        const native = action.startsWith("archive") || ["delete", "rename", "properties", "move", "duplicate", "link"].includes(action)
        const command = action === "duplicate" ? "copy" : action
        operation.command = (native ? [explorer, "--desktop-action", command, "--"]
                                    : ["python3", "-B", helper, action]).concat(paths)
        operation.running = true
    }

    CommandProcess {
        id: operation
        property var request: null
        stdout: StdioCollector { waitForEnd: true }
        onCompleted: (code, crashed) => {
            const {action, position, paths} = request
            const output = stdout.text
            request = null
            if (code === -1) {
                files.failed()
                return
            }
            if (action !== "properties") files.checkClipboard()
            let results
            try {
                results = output.split("\n").filter(Boolean).map(line => JSON.parse(line))
            } catch (error) {
                files.failed()
                return
            }
            // A cancellation (2) or a subsequent clipboard failure can
            // leave completed copies. Publish the paths the helper confirmed.
            if (crashed || (code !== 0 && code !== 2)) files.failed()
            if ((action === "paste" || action === "pasteShortcut") && results.length && !Array.isArray(results[0])) {
                if (!paths.length) files.pasteShortcuts(results[0], position)
                return
            }
            const created = results.map(row => row[0])
            if (action === "rename" && created.length)
                files.renamed(paths[0], created[0])
            if (action === "drop" || action === "paste" || action === "duplicate")
                files.imported(created, position, action === "duplicate" ? paths.slice(1) : [])
            if (action.startsWith("archive") && created.length)
                files.imported(created.filter(path => path.slice(0, path.lastIndexOf("/")) === files.directory), position, [])
        }
    }

    onEntered: drag => {
        if (drag.hasUrls && (drag.supportedActions & Qt.CopyAction)) drag.accept(Qt.CopyAction)
        else drag.accepted = false
    }
    onDropped: drop => {
        if (!drop.hasUrls || !(drop.supportedActions & Qt.CopyAction)) return
        const urls = Array.from(drop.urls, url => url.toString())
        drop.accept(Qt.CopyAction)
        transfer("drop", urls, Qt.point(drop.x, drop.y))
    }
}
