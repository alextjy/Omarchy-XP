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
    readonly property string phase: active && version && report.current === version ? report.status : "idle"
    readonly property string state: phase === "starting" ? "checking" : phase
    readonly property bool busy: state === "checking" || state === "installing"
    readonly property bool available: phase !== "idle" && !!report.latest && report.latest !== version
    readonly property double deadline: {
        if (phase === "starting") return report.checkedAt + 12000
        if (phase === "checking") return report.checkedAt + 90000
        if (phase === "installing") return report.checkedAt + 3600000
        return 0
    }
    onActiveChanged: if (!active) report = {}

    function check(scheduled) {
        if (!active || !version || busy) return
        lastAttempt = Date.now()
        report = {status: "starting", current: version, checkedAt: lastAttempt, latest: available ? report.latest : ""}
        // The installer restarts the shell, so it must outlive the widget.
        Util.execArgv([installDir + "/luna", "update", scheduled ? "--scheduled" : "--check"])
    }

    function receive(result) {
        if (!active) return
        const valid = Number.isInteger(result?.checkedAt) && result.checkedAt > 0 && result.checkedAt <= Date.now()
            && typeof result.current === "string" && result.current
            && (result.latest === undefined || typeof result.latest === "string")
            && (result.status !== "available" || result.latest)
            && ["available", "current", "checking", "installing", "failed"].includes(result.status)
        // A file notification from the previous check can arrive after the click.
        if (phase === "starting" && (!valid || result.current !== version || result.checkedAt < lastAttempt)) return
        report = valid ? result : {}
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
                updater.receive(JSON.parse(text()))
            } catch (error) {
                updater.receive(null)
            }
        }
        onLoadFailed: updater.receive(null)
    }
    Timer {
        running: updater.deadline > 0
        interval: Math.max(1, updater.deadline - Date.now())
        onTriggered: if (updater.busy) updater.report = Object.assign({}, updater.report, {status: "failed"})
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
