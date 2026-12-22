pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

QtObject {
    id: sync
    required property bool available
    property string phase: "off"
    readonly property bool active: phase === "starting" || phase === "pairing" || phase === "connected"
    property var pairing: null

    function status(showPairing) {
        const result = {enabled: active, phase}
        if (showPairing && pairing) result.pairing = pairing
        return result
    }

    function stop(failed = false) {
        phase = failed ? "failed" : "off"
        pairing = null
        bridge.running = false
    }

    function run(action, enabled, showPairing = false) {
        if (action === "clipboardStatus") return status(showPairing)
        if (action !== "syncClipboard" || typeof enabled !== "boolean") return {error: "invalid"}
        if (!enabled) stop()
        else if (!active) {
            if (!available) {
                stop(true)
                return {error: "unavailable"}
            }
            if (bridge.running) return {error: "busy"}
            phase = "starting"
            bridge.running = true
        }
        return status(true)
    }

    function copied(text) {
        if (phase !== "connected" || !text || text.length > 131072) return
        bridge.write(JSON.stringify(text) + "\n")
    }

    function receive(line) {
        if (!available || !active) return
        let value
        try { value = JSON.parse(line) } catch (_) { stop(true); return }
        if (phase === "starting" && value.address && value.code) {
            pairing = value
            phase = "pairing"
        } else if (phase === "pairing" && value.ready === true) {
            pairing = null
            phase = "connected"
        }
    }

    onAvailableChanged: if (!available && active) stop()
    Component.onDestruction: stop()

    readonly property Timer startup: Timer {
        running: sync.phase === "starting"
        interval: 6000
        onTriggered: sync.stop(true)
    }
    readonly property Process bridge: Process {
        command: ["/usr/bin/python3", "-B", "-m", "luna_installer.control.phone_clipboard"]
        workingDirectory: Quickshell.env("HOME") + "/.config/omarchy/themes/omarchy-xp"
        stdinEnabled: true
        stdout: SplitParser { onRead: line => sync.receive(line) }
        onExited: code => {
            if (sync.active) sync.stop(code !== 0 || sync.phase !== "connected")
        }
    }
}
