pragma ComponentBehavior: Bound
import QtQuick
import "SelectionOptions.js" as Selection

// One instance for all screens. Omarchy owns the history, including filtering
// sensitive offers, persistence, deduplication and image expiry.
QtObject {
    id: clips
    required property var manager
    required property var selection
    property var phone: null
    property var history: null
    property var offers: ({})
    property var capture: null
    property var replay: null
    property var pinnedOrigins: new Map()
    readonly property int captureTimeout: 1500
    property int serial: 0

    function originFor(item) {
        return item.version ? pinnedOrigins.get(item.version) : item.origin
    }

    function reusing(item) {
        const origin = originFor(item)
        replay = origin ? {token: origin.token, until: Date.now() + captureTimeout} : null
    }

    function rememberPin(version, origin) {
        // ListView converts modelData through QVariant, losing object identity.
        const original = origin && history?.find(row => row.origin?.token === origin.token)
        if (!original) return
        const pins = new Map(pinnedOrigins)
        pins.set(version, original.origin)
        pinnedOrigins = pins
    }

    // Text and PNG can arrive independently from the same Wayland selection.
    // When two applications race a watcher, neither result is attributable.
    function offered(window, text, image, plain = !image) {
        const appId = window?.appId ?? ""
        const excluded = !!appId && Selection.blocked(selection, appId)
        const allowed = /^[a-zA-Z0-9][a-zA-Z0-9_.+\-]{0,159}$/.test(appId)
            && appId !== "org.quickshell" && !excluded
        const now = Date.now()
        for (const kind of ["text", "image"]) {
            if (!(kind === "text" ? text : image)) continue
            const origin = allowed ? {appId, app: window.name || appId, token: now + "-" + ++serial} : null
            const pending = offers[kind]?.until >= now ? offers[kind] : null
            const conflict = pending && (pending.conflict || pending.origin?.appId !== origin?.appId)
            const remaining = (pending?.remaining ?? 0) + 1
            const reuse = !appId && replay?.until >= now ? replay.token : null
            const blocked = !!pending?.blocked || !plain || excluded
            offers[kind] = {until: now + captureTimeout, origin, reuse, conflict, remaining, blocked}
        }
        replay = null
    }

    function sameEntry(left, right) {
        if (left?.type === "image")
            return right?.type === "image" && left.path === right.path
                && left.gen === right.gen && left.inode === right.inode
        return !!left?.text && left.text === right?.text
    }

    function refresh() {
        const entries = manager?.history
        const incoming = capture
        capture = null
        if (!entries?.length) {
            offers = {}
            replay = null
            pinnedOrigins = new Map()
            history = entries ? [] : null
            return
        }
        // Omarchy recreates row objects on insertion. Reuse only exact matches,
        // never an index, a preview prefix, or a previous image at the same path.
        const texts = new Map()
        const images = new Map()
        for (const old of history ?? []) {
            if (!old.origin) continue
            if (old.type === "image") images.set(old.path, old)
            else texts.set(old.text, old)
        }
        history = entries.map((entry, index) => {
            const row = typeof entry === "string" ? {type: "text", text: entry} : entry
            const old = row.type === "image" ? images.get(row.path) : texts.get(row.text)
            let origin = old && sameEntry(old, row) ? old.origin : null
            if (index === 0 && incoming && sameEntry(incoming.entry, row)) {
                // A shelf copy re-offers the same text or content-addressed
                // image. Preserve only the origin of the exact row activated.
                origin = incoming.reuse && incoming.reuse === old?.origin?.token ? old.origin : incoming.origin
            }
            return Object.assign({}, row, {origin})
        })
        if (pinnedOrigins.size) {
            const retained = new Set(history.map(row => row.origin))
            pinnedOrigins = new Map(Array.from(pinnedOrigins).filter(([, origin]) => retained.has(origin)))
        }
    }

    onManagerChanged: {
        offers = {}
        history = null
        capture = null
        replay = null
        pinnedOrigins = new Map()
        refresh()
    }
    readonly property Connections events: Connections {
        target: clips.manager
        ignoreUnknownSignals: true

        // Omarchy publishes a fresh persistable entry just before updating
        // history. Loading, removing and restoring entries skip this signal.
        function onPersistableEntryChanged() {
            const entry = clips.manager.persistableEntry
            clips.capture = null
            if (!entry || !clips.manager.historyLoaded) return
            const offer = clips.offers[entry.type]
            const pending = offer?.until >= Date.now() ? offer : null
            if (pending && --pending.remaining === 0) delete clips.offers[entry.type]
            const valid = pending && !pending.conflict
            if (entry.type === "text" && !pending?.blocked && !pending?.conflict)
                clips.phone?.copied(entry.text)
            clips.capture = {entry, origin: valid ? pending.origin : null, reuse: valid ? pending.reuse : null}
            Qt.callLater(clips.discardCapture)
        }
        function onHistoryChanged() { clips.refresh() }
    }
    function discardCapture() { capture = null }

    function sources() {
        if (!history) return {error: "unavailable"}
        return {items: history.map((row, index) => ({
            index, type: row.type === "image" ? "image" : "text",
            source: row.origin ? "inferred" : "unknown",
            appId: row.origin?.appId ?? "", app: row.origin?.app ?? ""
        }))}
    }
}
