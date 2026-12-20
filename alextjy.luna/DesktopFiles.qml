pragma ComponentBehavior: Bound
import QtQuick
import Qt.labs.folderlistmodel
import Quickshell
import Quickshell.Io
import qs.Commons

DropArea {
    id: files
    required property var strings
    required property string explorer
    required property var archiveExtensions
    onArchiveExtensionsChanged: if (ready) read()
    required property var volumeExtensions
    onVolumeExtensionsChanged: if (ready) read()
    required property var ageExtensions
    onAgeExtensionsChanged: if (ready) read()
    required property var vaultMarkers
    onVaultMarkersChanged: if (ready) read()
    readonly property string directory: Quickshell.env("HOME") + "/Desktop"
    readonly property string helper: decodeURIComponent(Qt.resolvedUrl("desktop-files").toString().replace(/^(file|qs):\/\//, ""))
    property var items: []
    property var thumbnails: ({})
    property var clipboard: ({})
    readonly property var cutPaths: clipboard.cut ?? []
    property bool ready: false
    readonly property bool busy: operation.running
    signal imported(var paths, point position, var sources)
    signal pasteShortcuts(var data, point position)
    signal renamed(string before, string after)

    function failed() {
        Util.execArgv(["omarchy-notification-send", "Luna", strings.t("fileError")])
    }

    function refresh() {
        const retained = {}
        for (const key in thumbnails) {
            if (thumbnails[key]) retained[key] = thumbnails[key]
        }
        thumbnails = retained
        if (!makeFolder.running) makeFolder.running = true
    }

    Process {
        id: makeFolder
        running: true
        command: ["mkdir", "-p", "--", files.directory]
        onExited: code => {
            if (code !== 0) {
                files.failed()
                return
            }
            listing.folder = Util.fileUrl(files.directory)
            files.read()
        }
    }

    function art(name, folder) {
        if (folder) return "folder"
        const lower = name.toLowerCase()
        if (archiveExtensions.some(extension => lower.endsWith(extension))) return "archive"
        if (ageExtensions.some(extension => lower.endsWith(extension))) return "age"
        if (vaultMarkers.includes(name)) return "cryptomator"
        if (volumeExtensions.some(extension => lower.endsWith(extension))) return "veracrypt"
        const suffix = name.split(".").pop().toLowerCase()
        if (/^(png|jpe?g|bmp|gif|tiff?|ico|webp|svg|avif|heic|heif|jxl)$/.test(suffix)) return "image"
        if (/^(wav|mp3|m4a|flac|ogg|wma|aac|opus|mid)$/.test(suffix)) return "audio"
        if (/^(mkv|mov|mp4|m4v|wmv|avi|webm|mpe?g|ogv|3gp|flv|ts|m2ts)$/.test(suffix)) return "video"
        if (/^(txt|md|rtf|docx?|odt|pdf|csv|log)$/.test(suffix)) return "text"
        if (/^(exe|com|desktop|appimage)$/.test(suffix)) return "app"
        if (/^(ini|cfg|conf|toml|yaml|json|xml)$/.test(suffix)) return "config"
        return "file"
    }

    function read() {
        if (listing.status !== FolderListModel.Ready) return
        const rows = []
        const retained = {}
        for (let i = 0; i < listing.count; i++) {
            const name = listing.get(i, "fileName")
            const path = listing.get(i, "filePath")
            const kind = art(name, listing.isFolder(i))
            const item = {key: "file:" + name, name, path, art: kind,
                size: listing.get(i, "fileSize"), modified: listing.get(i, "fileModified").getTime(),
                type: kind === "folder" ? "" : listing.get(i, "fileSuffix").toLowerCase()}
            if (kind === "image" || kind === "video") {
                item.mediaKey = JSON.stringify([path, listing.get(i, "fileModified"), listing.get(i, "fileSize")])
                if (item.mediaKey in thumbnails) retained[item.mediaKey] = thumbnails[item.mediaKey]
            }
            rows.push(item)
        }
        items = rows
        ready = true
        thumbnails = retained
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
        if (decoder.running) return
        const batch = items.filter(item => item.mediaKey && !(item.mediaKey in thumbnails)).slice(0, 16)
        if (!batch.length) return
        // Even a failed decoder counts as attempted until the next refresh.
        const pending = Object.assign({}, thumbnails)
        for (const item of batch) pending[item.mediaKey] = ""
        thumbnails = pending
        decoder.batch = batch
        decoder.command = ["env", "QT_QPA_PLATFORM=offscreen", explorer,
            "--desktop-action", "thumbnails", "--"].concat(batch.map(item => item.path))
        decoder.running = true
    }

    Process {
        id: decoder
        property var batch: []
        stdout: StdioCollector {
            waitForEnd: true
            onStreamFinished: {
                const results = new Map()
                for (const line of text.split("\n")) {
                    if (!line) continue
                    const result = JSON.parse(line)
                    if (result.png) results.set(result.path, "data:image/png;base64," + result.png)
                }
                const next = Object.assign({}, files.thumbnails)
                for (const item of decoder.batch) {
                    if (files.items.some(row => row.mediaKey === item.mediaKey))
                        next[item.mediaKey] = results.get(item.path) ?? ""
                }
                files.thumbnails = next
            }
        }
        onExited: Qt.callLater(files.nextBatch)
    }

    function checkClipboard() {
        if (formats.running) formats.pending = true
        else formats.running = true
    }

    Connections {
        target: Quickshell
        function onClipboardTextChanged() {
            if (files.cutPaths.length || files.clipboard.paste || files.clipboard.shortcuts?.length)
                files.checkClipboard()
        }
    }

    Process {
        id: formats
        property bool pending: false
        command: ["python3", "-B", files.helper, "clipboard"]
        stdout: StdioCollector {
            waitForEnd: true
            onStreamFinished: files.clipboard = text ? JSON.parse(text) : {}
        }
        onExited: {
            if (pending) {
                pending = false
                Qt.callLater(files.checkClipboard)
            }
        }
    }

    function transfer(action, paths, position = Qt.point(-1, -1)) {
        if (operation.running) {
            files.failed()
            return
        }
        operation.action = action
        operation.position = position
        operation.paths = paths
        operation.results = []
        const native = action.startsWith("archive") || ["delete", "rename", "properties", "move", "duplicate", "link"].includes(action)
        const command = action === "duplicate" ? "copy" : action
        operation.command = (native ? [explorer, "--desktop-action", command, "--"]
                                    : ["python3", "-B", helper, action]).concat(paths)
        operation.running = true
    }

    Process {
        id: operation
        property string action
        property point position
        property var paths
        property var results
        stdout: StdioCollector {
            waitForEnd: true
            onStreamFinished: {
                operation.results = text.split("\n").filter(Boolean).map(line => JSON.parse(line))
            }
        }
        onExited: code => {
            if (code !== 0 && code !== 2) files.failed()
            if ((action === "paste" || action === "pasteShortcut") && results.length && !Array.isArray(results[0])) {
                if (!paths.length) files.pasteShortcuts(results[0], position)
                files.checkClipboard()
                return
            }
            const created = results.map(row => row[0])
            if (action === "rename" && created.length)
                files.renamed(paths[0], created[0])
            if (action === "drop" || action === "paste" || action === "duplicate")
                files.imported(created, position, action === "duplicate" ? paths.slice(1) : [])
            if (action.startsWith("archive") && created.length)
                files.imported(created.filter(path => path.slice(0, path.lastIndexOf("/")) === files.directory), position, [])
            if (action !== "properties") files.checkClipboard()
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
