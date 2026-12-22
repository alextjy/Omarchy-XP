import QtQuick
import Quickshell.Io

// Each child owns its pipe and D-Bus connection. The lid watcher runs
// independently so losing the Bluetooth adapter cannot suppress a lock.
Item {
    id: radio
    required property string identity
    property bool monitorLid: false
    property url program: Qt.resolvedUrl("luna-nearby")
    readonly property bool failed: retry.running
    signal reading(string fingerprint, int rssi, double at)
    signal disconnected()
    signal reset(bool sleep)
    signal lidState(bool closed, bool sleeping, double at)

    function receive(line) {
        let sample
        try { sample = JSON.parse(line) } catch (_) { return }
        if (!sample) return
        if (monitorLid) {
            if (sample.event === "lid" && typeof sample.closed === "boolean"
                    && typeof sample.sleeping === "boolean" && Number.isSafeInteger(sample.at))
                lidState(sample.closed, sample.sleeping, sample.at)
            return
        }
        if (sample.event === "disconnected") {
            disconnected()
            return
        }
        if (sample.event === "reset") {
            reset(sample.sleep === true)
            return
        }
        if (sample.event !== "reading" || !Number.isSafeInteger(sample.at)
                || sample.at > Date.now() || Date.now() - sample.at > 1500
                || !Number.isInteger(sample.rssi) || sample.rssi >= 0 || sample.rssi < -126
                || typeof sample.fingerprint !== "string" || !/^[0-9a-f]{64}$/.test(sample.fingerprint)
                || (identity && identity !== sample.fingerprint)) return
        reading(sample.fingerprint, sample.rssi, sample.at)
    }

    Process {
        id: worker
        running: true
        command: [decodeURIComponent(radio.program.toString().replace(/^(file|qs):\/\//, "")),
                  radio.monitorLid ? "--lid" : radio.identity || "--pair"]
        stdout: SplitParser { onRead: line => radio.receive(line) }
        onExited: {
            if (radio.monitorLid) radio.reset(false)
            else radio.disconnected()
            retry.restart()
        }
    }
    Timer {
        id: retry
        interval: 7000
        onTriggered: worker.running = true
    }
}
