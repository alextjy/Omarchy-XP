import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.UPower
import qs.Commons

Item {
    id: status
    required property bool active
    required property bool locked
    required property bool autoUpdateAppImages
    required property int minutes
    required property string program
    property var report: ({})
    property double lastAttempt: 0
    readonly property var coreSources: ["Omarchy", "Pacman", "AUR", "mise", "Plugins"]
    readonly property var optionalSources: ["npm", "uv", "Flatpak", "AppImage"]
    readonly property var names: namesFor(report)
    readonly property var sources: names.filter(name => report[name]?.items?.length > 0)
    readonly property int count: sources.reduce((total, name) => total + report[name].items.length, 0)

    function namesFor(data) {
        return coreSources.concat(optionalSources.filter(name => data[name] !== undefined))
    }

    function validReport(data) {
        if (!Number.isInteger(data?.checkedAt) || data.checkedAt <= 0 || data.checkedAt > Date.now()) return false
        return namesFor(data).every(name => {
            const group = data[name]
            return typeof group?.error === "string" && Array.isArray(group.items)
                && group.items.every(row => Array.isArray(row) && row.length === 3
                    && row.every(field => typeof field === "string"))
        })
    }

    // The window survives shell and plugin reloads. Its atomic session
    // report also lets an incoming primary screen resume the same schedule.
    FileView {
        path: status.active ? Quickshell.env("XDG_RUNTIME_DIR") + "/alextjy.luna-updates.json" : ""
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            try {
                const data = JSON.parse(text())
                status.report = status.validReport(data) ? data : {}
            } catch (error) {
                status.report = {}
                console.warn("Luna: invalid update report", error)
            }
        }
        onLoadFailed: error => {
            if (error === FileViewError.FileNotFound) status.report = {}
        }
    }

    Timer {
        running: status.active && !status.locked && status.minutes > 0
        repeat: true
        interval: {
            const period = status.minutes * 60000
            const last = Math.max(status.lastAttempt, status.report.checkedAt ?? 0)
            return Math.max(3000, Math.min(period, last + period - Date.now()))
        }
        onTriggered: {
            status.lastAttempt = Date.now()
            const args = [status.program, "--check-updates"]
            if (status.autoUpdateAppImages && !UPower.onBattery) args.push("--auto-update-appimages")
            Util.execArgv(args)
        }
    }
}
