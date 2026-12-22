pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.UPower
import qs.Commons

Item {
    id: service
    required property bool primary
    required property bool locked
    required property var strings
    property var updateStatus: null
    readonly property string program: Quickshell.env("HOME") + "/.local/bin/omarchy-xp"
    readonly property string path: I18n.configHome + "/omarchy/luna-widgets.json"
    readonly property bool savingPower: !!settings.powerSave && UPower.onBattery
    property var snapshot: ({})
    readonly property var settings: snapshot.settings ?? {}
    readonly property var catalog: snapshot.catalog ?? []
    readonly property var instances: snapshot.instances ?? []
    property string selected: ""
    property string errorMessage: ""
    property bool editing: false
    property var queue: []
    property var current: null
    readonly property bool busy: !!current || queue.length > 0
    readonly property var outputs: Quickshell.screens.map(s => s.name)
    readonly property bool showing: primary && !!settings.enabled && !locked
    signal packageFinished(string action, string directory, var result, string message)

    function title(spec) {
        return spec?.translations?.[strings.language]?.name ?? spec?.translations?.en?.name
            ?? spec?.name ?? (spec ? strings.t("widget." + spec.template) : "")
    }
    function find(id) {
        return catalog.find(entry => entry.id === id)
    }
    function configure(changes) {
        run(["settings", "-"], changes)
    }
    function patch(key, changes) {
        run(["set", key, "-"], changes)
    }
    function run(args, changes = null) {
        if (!primary) return
        if (args[0] === "list" && queue.some(item => item.args[0] === "list")) return
        queue.push({args, changes})
        start()
    }
    function develop(action, parameters) {
        if (!primary || locked || busy) return
        queue.push({args: [action], changes: parameters, development: true})
        start()
    }
    function start() {
        if (current || !queue.length || !primary) return
        current = queue.shift()
        command.command = current.development
            ? [program, "run", "widget." + current.args[0], "-", "--json"]
            : [program, "widget", ...current.args]
        command.stdinEnabled = !!current.changes
        command.running = true
        timeout.restart()
    }
    function finish(ok) {
        if (!current) return
        timeout.stop()
        let result
        if (ok || current.development) {
            try { result = JSON.parse(command.stdout.text) } catch (e) { ok = false }
        }
        const report = result?.instances && result?.catalog && result?.settings
        const message = ok && (report || current.development) ? ""
            : result?.error?.detail || result?.error?.message || command.stderr.text.trim()
                || strings.t("widget.error")
        if (ok && report) {
            if (JSON.stringify(result) !== JSON.stringify(snapshot)) snapshot = result
            if (result.selected) selected = result.selected
            if (settings.locked || !settings.enabled) editing = false
            if (current.args[0] !== "list") errorMessage = ""
            scheduleAlarm()
        } else if (!current.development) {
            errorMessage = message.slice(0, 500)
            if (current.args[0] !== "list") Util.execArgv(["omarchy-notification-send", "Luna", errorMessage])
        }
        if (current.development && !locked) {
            const directory = current.changes.directory ?? current.changes.target
            packageFinished(current.args[0], directory, result, message.slice(0, 1600))
        }
        current = null
        Qt.callLater(start)
    }
    onPrimaryChanged: {
        if (primary) refresh.restart()
        else {
            queue = []
            current = null
            command.running = false
        }
    }
    Component.onCompleted: if (primary) refresh.restart()
    FileView {
        path: service.primary ? service.path : ""
        watchChanges: service.primary
        printErrors: false
        preload: false
        onFileChanged: refresh.restart()
    }
    Timer { id: refresh; interval: 80; onTriggered: service.run(["list"]) }
    Timer {
        id: timeout
        interval: 25000
        onTriggered: {
            command.running = false
            service.finish(false)
        }
    }
    Process {
        id: command
        onStarted: {
            if (!service.current?.changes) return
            write(JSON.stringify(service.current.changes) + "\n")
            stdinEnabled = false
        }
        stdout: StdioCollector { waitForEnd: true }
        stderr: StdioCollector { waitForEnd: true }
        onExited: code => service.finish(code === 0)
    }

    // One deadline timer survives screen changes and hidden workspaces.
    function scheduleAlarm() {
        alarm.stop()
        if (!showing) return
        const pending = instances.filter(item => item.options.deadline > 0 && !item.hidden
            && find(item.id)?.template === "countdown")
        if (!pending.length) return
        const delay = Math.min(...pending.map(item => item.options.deadline)) - Date.now()
        alarm.interval = Math.min(60000, Math.max(1, delay))
        alarm.start()
    }
    onShowingChanged: Qt.callLater(scheduleAlarm)
    Timer {
        id: alarm
        onTriggered: {
            if (!service.showing) return
            const due = service.instances.filter(item => item.options.deadline > 0 && item.options.deadline <= Date.now()
                && !item.hidden && service.find(item.id)?.template === "countdown")
            if (!due.length) service.scheduleAlarm()
            for (const item of due) service.run(["expire", item.key, String(item.options.deadline)])
        }
    }
}
