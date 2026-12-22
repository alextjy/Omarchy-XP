pragma ComponentBehavior: Bound
import QtQuick
import "TaskModel.js" as TaskModel

Item {
    id: control
    required property bool locked
    required property var taskbar
    required property var desktopView
    required property string output
    readonly property var status: host.item?.status ?? {state: host.status === Loader.Error ? "failed" : "off"}
    readonly property bool active: ["starting", "waiting", "connected", "paused"].includes(status.state)
    readonly property bool connected: !locked && status.state === "connected"
    readonly property var snapshot: connected ? model(true) : null
    readonly property var handles: ({pending: [], next: 0})

    onLockedChanged: if (locked) host.item?.stop()
    onOutputChanged: if (connected && status.viewing) host.item.view(output)
    onSnapshotChanged: if (snapshot && !publish.running) publish.start()

    Loader {
        id: host
        active: false
        source: Qt.resolvedUrl("capture/").toString().replace(/^qs:/, "file:") + "Remote.qml"
    }

    Timer {
        id: publish
        interval: 36
        onTriggered: if (control.snapshot) host.item.publish(control.snapshot)
    }

    Connections {
        target: host.item
        function onRequest(action, args) {
            if (!control.connected) return
            const result = control.run(action, args)
            if (result.error) host.item.reply({error: result.error, operation: action})
            else if (action === "launch" || action === "focus") host.item.reply(result)
        }
    }

    // Use the same stable identifier as the preview. A task can appear
    // before Hyprland supplies its client. Keep only live fallback handles.
    function targets() {
        const pending = []
        const rows = taskbar.liveOrder.filter(task => !!task.window).map(task => {
            const found = handles.pending.find(item => item.window === task.window)
            const id = task.client?.lastIpcObject?.stableId
            if (!found && id) return {id: String(id), task}
            const entry = found ?? {window: task.window, id: "pending-" + (++handles.next)}
            pending.push(entry)
            return {id: entry.id, task}
        })
        handles.pending = pending
        return rows
    }

    function shortcuts() {
        return desktopView.icons.filter(icon => icon.entry && icon.key === "app:" + icon.entry.id
            && desktopView.shortcuts.includes(icon.entry.id))
    }

    function model(withIcons) {
        if (!taskbar || !desktopView?.iconGrid.ready) return {error: "unavailable"}
        const windows = targets().map(({id, task}) => {
            const window = task.window
            const entry = taskbar.entryFor(window)
            return {id, name: entry?.name || window.appId || window.title,
                    title: window.title.slice(0, 512), active: window.activated, minimized: task.minimized,
                    workspace: TaskModel.numbered(task.workspace) ? task.workspace : 0,
                    icon: withIcons ? iconSource(entry?.icon) : undefined}
        })
        const apps = shortcuts().map(icon => ({id: icon.entry.id, name: icon.name,
            icon: withIcons ? iconSource(icon.entry.icon) : undefined}))
        return {windows, apps}
    }

    function iconSource(name) {
        return desktopView.appLibrary?.iconIndex?.[name] || name || ""
    }

    function run(action, args = {}) {
        if (locked) return {error: "locked"}
        if (action === "status") return status
        if (action === "stop") {
            host.item?.stop()
            return status
        }
        if (action === "start") {
            if (args.confirm !== true) return {error: "permission"}
            if (active) return {error: "busy"}
            host.active = true
            return host.item?.start() ? status : {error: "unavailable"}
        }
        if (action === "list") return model(false)
        if (action === "focus" || action === "launch") {
            if (!taskbar || !desktopView?.iconGrid.ready) return {error: "unavailable"}
            if (action === "focus") {
                const task = targets().find(row => row.id === args.id)?.task
                if (!task?.window) return {error: "conflict"}
                taskbar.switchTo(task)
            } else {
                const icon = shortcuts().find(row => row.entry.id === args.id)
                if (!icon) return {error: "conflict"}
                desktopView.activate(icon)
            }
            return {requested: action, id: args.id}
        }
        if (!connected) return {error: "unavailable"}
        if (action === "view") {
            if (typeof args.enabled !== "boolean") return {error: "invalid"}
            if (args.enabled && !output) return {error: "unavailable"}
            host.item.view(args.enabled ? output : "", args.revision ?? 0)
            return {viewing: status.viewing, frame: status.frame}
        }
        if (!status.viewing || status.frame !== args.frame) return {error: "conflict"}
        if (action === "pointer") {
            if (!["tap", "right", "press", "move", "release", "up", "down"].includes(args.kind)
                    || ![args.x, args.y].every(v => Number.isInteger(v) && v >= 0 && v <= 10000))
                return {error: "invalid"}
            if (!host.item.point(args.frame, args.kind, args.x, args.y)) return {error: "unavailable"}
        } else if (action === "type") {
            const key = args.key ?? ""
            const text = args.text ?? ""
            if (typeof text !== "string" || text.length > 512 || text.includes("\0")
                    || (key === "" ? !text : text || !["Return", "BackSpace", "Escape", "Tab"].includes(key)))
                return {error: "invalid"}
            if (!host.item.type(args.frame, key, text)) return {error: "unavailable"}
        } else return {error: "unknown"}
        return {requested: action}
    }
}
