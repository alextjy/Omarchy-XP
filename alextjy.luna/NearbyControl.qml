pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Io
import qs.Commons
import "lock" as Lock
import "lock/Nearby.js" as Nearby

Item {
    id: control
    required property var host
    required property bool locked
    readonly property var options: host.nearby
    readonly property bool ready: host.ready && !locked
    readonly property bool paired: !!options.fingerprint
    readonly property bool pairing: window.running && !paired
    readonly property bool preview: ready && (pairing ||
        (paired && options.mode === "off" && (panels > 0 || window.running)))
    property bool switching: false
    property int panels: 0
    property bool panelPairing: false
    property bool detected: false
    property bool laptop: false
    property string candidate: ""
    property var sample: Nearby.initial()
    property double expires: 0
    readonly property string identity: options.fingerprint
    readonly property string mode: options.mode

    function clear() {
        candidate = ""
        sample = Nearby.initial()
    }

    function cancel() {
        window.stop()
        panelPairing = false
        expires = 0
        clear()
    }

    function observe(fingerprint, rssi, at) {
        if (!preview || (paired && fingerprint !== identity)) return
        if (candidate && candidate !== fingerprint && Nearby.fresh(sample, at)) return
        if (candidate !== fingerprint) sample = Nearby.initial()
        candidate = fingerprint
        sample = Nearby.observe(sample, rssi, at, options)
    }

    function status() {
        const now = Date.now()
        if (window.running && now >= expires) cancel()
        const result = {paired, pairing, preview, laptop, mode, near: options.near, far: options.far,
                        fingerprint: identity, candidate: "", rssi: null, armed: false, failed: false, lidFailed: false}
        if (preview) {
            result.failed = !!reader.item?.failed
            if (!result.failed && Nearby.fresh(sample, now) && sample.level !== null) {
                result.rssi = sample.level
                if (pairing) result.candidate = candidate
            }
        } else if (paired && mode !== "off") {
            const reply = IpcRegistry.call("lock", "nearbyStatus", [])
            try {
                const report = reply.ran && JSON.parse(reply.output)
                result.failed = !report || !!report.failed
                result.armed = !!report.armed
                result.lidFailed = !!report.lidFailed
                if (!result.failed && Number.isInteger(report.rssi) && report.rssi < 0 && report.rssi >= -126)
                    result.rssi = report.rssi
            } catch (_) { result.failed = true }
        }
        result.display = Nearby.display(identity || result.candidate)
        return result
    }

    function save(changes) {
        const next = changes ? Object.assign({}, host.values.nearby, changes) : undefined
        if (!host.update({nearby: next})) return {error: "save"}
        return status()
    }

    function run(action, args = {}, fromPanel = false) {
        if (locked) return {error: "locked"}
        if (!host.ready) return {error: "unavailable"}
        if (action === "status") return status()
        if (action === "cancel") {
            cancel()
            return status()
        }
        if (action === "pair" || action === "preview") {
            if (action === "pair" ? paired : !paired || mode !== "off") return {error: "conflict"}
            if (pairing) return {error: "busy"}
            panelPairing = fromPanel
            expires = Date.now() + window.interval
            window.restart()
            return status()
        }
        if (["trust", "forget", "mode"].includes(action) && args.confirm !== true)
            return {error: "permission"}
        if (action === "trust") {
            const current = status()
            if (!current.pairing || !current.candidate || current.candidate !== args.fingerprint)
                return {error: "conflict"}
            return save({fingerprint: current.candidate, near: Nearby.calibration(current.rssi),
                         mode: laptop ? "lid" : "off"})
        }
        if (!paired) return {error: "conflict"}
        if (action === "forget") return save(null)
        if (action === "mode" && Nearby.modes.includes(args.mode)) return save({mode: args.mode})
        if (action === "threshold" && Number.isInteger(args.near) && args.near >= -85 && args.near <= -35)
            return save({near: args.near})
        if (action === "adjust" && [-3, 3].includes(args.delta))
            return save({near: Math.max(-85, Math.min(-35, options.near + args.delta))})
        if (action === "calibrate") {
            const level = status().rssi
            return level === null ? {error: "unavailable"} : save({near: Nearby.calibration(level)})
        }
        return {error: "invalid"}
    }

    onReadyChanged: if (!ready) cancel()
    onIdentityChanged: {
        cancel()
        // A running --pair process must never become a bound preview.
        switching = true
        Qt.callLater(() => control.switching = false)
    }
    onModeChanged: cancel()
    onPreviewChanged: clear()
    onPanelsChanged: if (!panels && panelPairing) cancel()

    Process {
        running: !control.locked && !control.detected
        command: ["omarchy-hw-laptop"]
        onExited: code => {
            control.detected = true
            control.laptop = code === 0
        }
    }
    Timer {
        id: window
        interval: 120000
        onTriggered: control.cancel()
    }
    Loader {
        id: reader
        active: control.preview && !control.switching
        sourceComponent: Lock.NearbyRadio {
            identity: control.identity
            program: Qt.resolvedUrl("../alextjy.luna-lock/luna-nearby")
            onReading: (fingerprint, rssi, at) => control.observe(fingerprint, rssi, at)
            onReset: control.clear()
            onFailedChanged: if (failed) control.clear()
        }
    }
}
