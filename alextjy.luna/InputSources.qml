pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Wayland
import qs.Commons
import "PythonHelper.js" as Helper
import "../k1/qml/Tokens.js" as K1

Item {
    id: inputs
    required property var preferences
    readonly property var options: preferences.inputOptions
    readonly property var source: preferences.inputSource
    readonly property bool active: options.enabled && !preferences.inputConfiguring
    readonly property string policy: active ? JSON.stringify({
        fallback: options.fallback,
        rules: options.rules.filter(rule => rule.enabled),
        onFocus: options.onFocus,
        onSwitch: options.onSwitch
    }) : "{}"
    readonly property var window: active ? Hyprland.activeToplevel : null
    readonly property string context: {
        const client = window?.lastIpcObject
        const app = window?.wayland?.appId || client?.class
        if (!app) return ""
        return JSON.stringify({
            address: window.address, app, pid: client?.pid ?? 0,
            terminal: client?.tags?.includes("terminal") ?? false,
            title: options.rules.some(rule => rule.enabled && rule.kind === "title") ? window.title : ""
        })
    }
    onPolicyChanged: if (worker.running) configure.restart()
    onContextChanged: if (active && !focusDelay.running) focusDelay.start()
    onActiveChanged: {
        focusDelay.stop()
        focusDelay.fieldAddress = ""
        timeout.stop()
        locate.stop()
    }
    // A lock or a primary bar change can recreate this service with the same preferences.
    Component.onCompleted: preferences.renewShortcuts()

    function send(command) {
        if (!worker.running) return
        // A shortcut or preview can arrive in the same turn as a policy edit.
        if (configure.running) configure.flush()
        worker.write(JSON.stringify(command) + "\n")
    }

    function accept(status) {
        preferences.inputStatus = status
        if (status.show) indicate()
    }

    function activeWindow() {
        return context ? JSON.parse(context) : {}
    }

    function request(action) {
        if (action === "show") send({action})
        else if (active) send({action, window: activeWindow()})
    }

    function indicate() {
        locate.stop()
        if (!source) return
        if (options.position === "center" || options.position === "bottom") {
            indicator.place(Hyprland.focusedMonitor?.name)
            return
        }
        // Older frames can still display a centered indicator during an upgrade.
        locate.restart()
        Hyprland.dispatch("function() if hl.plugin.luna and hl.plugin.luna.inputPosition then hl.plugin.luna.inputPosition("
            + (options.position === "caret") + ") end end")
    }

    Connections {
        target: inputs.preferences
        function onInputCommand(action) { inputs.request(action) }
    }
    // Most tab and foreground job changes also change the window title.
    // Refresh promptly, even when no rule needs the title itself.
    Connections {
        target: inputs.window
        enabled: !!inputs.preferences.inputStatus.tracking
        function onTitleChanged() { if (!focusDelay.running) focusDelay.start() }
    }
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "configreloaded") configure.restart()
            // Fcitx creates its virtual keyboard when a field is focused.
            // Its initial keymap is not a manual layout change.
            if (event.name === "activelayout" && !event.data.startsWith("hl-virtual-keyboard")) {
                devices.typed = event.data.split(",")[0]
                devices.restart()
            }
            if (event.name !== "custom" || !event.data.startsWith("luna-input,")) return
            const [, kind, value, x, y] = event.data.split(",")
            if (kind === "at" && locate.running) {
                locate.stop()
                indicator.place(value, Number(x), Number(y))
            }
            if (!inputs.active) return
            if (kind === "field") {
                focusDelay.fieldAddress = value
                focusDelay.restart()
            }
            if (kind === "show") inputs.request("show")
            if (kind === "dimmer" || kind === "brighter")
                Util.execArgv(["omarchy-brightness-keyboard", kind === "dimmer" ? "down" : "up"])
            if (kind === "key") {
                const action = inputs.preferences.inputAction(event.data)
                if (action) inputs.request(action)
            }
        }
    }

    // Reuse Omarchy's watcher for Fcitx triggers, group changes and restarts.
    Connections {
        target: InputMethodState
        function onStateChanged() { if (!focusDelay.running) inputs.send({}) }
    }
    Connections {
        target: InputDevices
        function onChanged() { devices.restart() }
    }

    Timer {
        id: configure
        interval: 0
        function flush() {
            stop()
            const command = {options: JSON.parse(inputs.policy), window: inputs.activeWindow(), devices: ""}
            if (worker.running) worker.write(JSON.stringify(command) + "\n")
        }
        onTriggered: flush()
    }
    Timer {
        id: focusDelay
        property string fieldAddress: ""
        interval: 65
        onTriggered: {
            const window = inputs.activeWindow()
            const field = !!fieldAddress && fieldAddress === String(window.address).replace(/^0x/, "")
            fieldAddress = ""
            inputs.send({window, field})
        }
    }
    Timer {
        id: devices
        property string typed: ""
        interval: 40
        onTriggered: inputs.send({devices: typed})
    }
    Timer { id: locate; interval: 100; onTriggered: indicator.place(Hyprland.focusedMonitor?.name) }
    Timer { id: timeout; interval: inputs.options.duration }

    PythonStream {
        id: worker
        command: Helper.command(Qt.resolvedUrl("input_sources.py"))
        onStarted: configure.restart()
        stdout: SplitParser {
            onRead: line => Helper.readLine(line, "Luna input sources", inputs.accept)
        }
        onInterrupted: {
            configure.stop()
            locate.stop()
            timeout.stop()
            inputs.preferences.inputStatus = {sources: [], current: "", warning: "inputFailed"}
        }
    }

    PanelWindow {
        id: indicator
        property point origin: Qt.point(0, 0)
        function place(output, x, y) {
            const target = Quickshell.screens.find(item => item.name === output) ?? Quickshell.screens[0]
            if (!target || !inputs.source) return
            screen = target
            const gap = Style.space(K1.inset)
            const horizontal = Number.isFinite(x) ? x + gap : (target.width - implicitWidth) / 2
            let vertical = (target.height - implicitHeight) / 2
            if (Number.isFinite(y)) vertical = y + implicitHeight + gap < target.height ? y + gap : y - gap - implicitHeight
            else if (inputs.options.position === "bottom") vertical = target.height - implicitHeight - Style.space(64)
            origin = Qt.point(Math.round(horizontal), Math.round(vertical))
            timeout.restart()
        }
        visible: timeout.running && !!inputs.source
        anchors { left: true; top: true }
        margins.left: Math.max(0, Math.min(origin.x, (screen?.width ?? 0) - implicitWidth))
        margins.top: Math.max(0, Math.min(origin.y, (screen?.height ?? 0) - implicitHeight))
        implicitWidth: Math.min(screen?.width ?? 0, Style.space(320), badge.width + name.implicitWidth
            + 2 * Style.space(K1.tight) + Style.space(K1.gap))
        implicitHeight: Math.max(Style.space(K1.buttonHeight), name.implicitHeight + 2 * Style.space(K1.tight))
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.namespace: "luna-input"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
        mask: Region {}
        color: "transparent"

        Rectangle {
            anchors.fill: parent
            color: K1.tooltip
            border.color: K1.text
            Rectangle {
                id: badge
                x: Style.space(K1.tight)
                y: x
                height: parent.height - 2 * y
                width: Math.max(height, code.implicitWidth + 2 * Style.space(K1.tight))
                color: K1.lockBlue
                Text {
                    id: code
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: inputs.source?.short ?? ""
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    font.bold: true
                    color: K1.paper
                }
            }
            Text {
                id: name
                anchors.left: badge.right
                anchors.leftMargin: Style.space(K1.gap)
                anchors.right: parent.right
                anchors.rightMargin: Style.space(K1.tight)
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: inputs.source?.label ?? ""
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                color: K1.text
            }
        }
    }
}
