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
    function start() {
        if (current || !queue.length || !primary) return
        current = queue.shift()
        command.command = [program, "widget", ...current.args]
        command.running = true
        timeout.restart()
    }
    function finish(ok) {
        if (!current) return
        timeout.stop()
        let result
        if (ok) {
            try { result = JSON.parse(command.stdout.text) } catch (e) { ok = false }
        }
        if (ok && result?.instances && result?.catalog && result?.settings) {
            if (JSON.stringify(result) !== JSON.stringify(snapshot)) snapshot = result
            if (result.selected) selected = result.selected
            if (settings.locked || !settings.enabled) editing = false
            if (current.args[0] !== "list") errorMessage = ""
            scheduleAlarm()
        } else {
            errorMessage = command.stderr.text.trim().slice(0, 500) || strings.t("widget.error")
            if (current.args[0] !== "list") Util.execArgv(["omarchy-notification-send", "Luna", errorMessage])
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
    // The first widget can be placed by a CLI while the desktop is already running.
    FileView {
        path: service.primary && !service.instances.length ? I18n.configHome + "/omarchy" : ""
        watchChanges: !!path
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
        stdinEnabled: true
        onStarted: if (service.current?.changes) write(JSON.stringify(service.current.changes) + "\n")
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
