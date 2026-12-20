import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons

Item {
    id: updater
    required property bool active
    required property int minutes
    readonly property string installDir: Quickshell.env("HOME") + "/.config/omarchy/themes/omarchy-xp"
    readonly property string version: installed.text().trim()
    property var report: ({})
    property double lastAttempt: 0
    readonly property string state: pending.running ? "checking"
        : report.current === version && report.status ? report.status : "idle"
    readonly property bool busy: state === "checking" || state === "installing"
    readonly property bool available: !!report.latest && report.latest !== version && report.current === version

    function check(scheduled) {
        if (!active || busy) return
        lastAttempt = Date.now()
        pending.restart()
        // The installer restarts the shell, so it must outlive the widget.
        Util.execArgv([installDir + "/luna", "update", scheduled ? "--scheduled" : "--check"])
    }

    FileView {
        id: installed
        path: updater.active ? updater.installDir + "/VERSION" : ""
        printErrors: false
        blockAllReads: true
        watchChanges: true
        onFileChanged: reload()
    }
    FileView {
        path: updater.active ? Quickshell.env("XDG_RUNTIME_DIR") + "/alextjy.luna-release.json" : ""
        printErrors: false
        watchChanges: true
        blockAllReads: true
        onFileChanged: reload()
        onLoaded: {
            try {
                const result = JSON.parse(text())
                if (!Number.isFinite(result?.checkedAt) || result.checkedAt <= 0 || result.checkedAt > Date.now()
                    || !result.current || (result.status === "available" && !result.latest)
                    || !["available", "current", "checking", "installing", "failed"].includes(result.status))
                    throw new Error("Invalid release status")
                updater.report = result
                pending.stop()
                timeout.stop()
                if (updater.busy) {
                    const limit = updater.state === "checking" ? 90000 : 3600000
                    timeout.interval = Math.max(1, result.checkedAt + limit - Date.now())
                    timeout.start()
                }
            } catch (error) {
                updater.report = {}
            }
        }
        onLoadFailed: updater.report = {}
    }
    Timer {
        id: pending
        interval: 12000
        onTriggered: updater.report = {status: "failed", current: updater.version}
    }
    Timer {
        id: timeout
        onTriggered: updater.report = Object.assign({}, updater.report, {status: "failed"})
    }
    Timer {
        running: updater.active && updater.version !== "" && updater.minutes > 0 && !updater.busy
        repeat: true
        interval: {
            const period = updater.minutes * 60000
            const last = Math.max(updater.lastAttempt, updater.report.current === updater.version ? updater.report.checkedAt ?? 0 : 0)
            return Math.max(5000, Math.min(period, last + period - Date.now()))
        }
        onTriggered: updater.check(true)
    }
}
