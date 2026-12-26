pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import Quickshell.Io
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons
import "PythonHelper.js" as Helper
import "SelectionOptions.js" as Clip
import "TaskModel.js" as Tasks
import "../k1/qml/Tokens.js" as K1

PanelWindow {
    id: bar
    required property var strings
    required property var options
    required property string explorer
    signal settings(string output)
    property var request: null
    property var result: null
    property int cursor: -1
    readonly property var actions: result ? Clip.available(options, result, request.clipboard) : []
    // When the shell starts with a window already focused, Hyprland's
    // activeToplevel may be empty until the first focus change.
    readonly property var client: Hyprland.activeToplevel ?? Hyprland.toplevels.values.find(item => item.wayland?.activated)
    readonly property string address: Tasks.addressOf(client)
    readonly property string app: client?.wayland?.appId || client?.lastIpcObject?.class || ""
    readonly property int cell: Style.space(40)
    readonly property int padding: Style.space(K1.tight)
    readonly property int tail: Style.space(7)
    readonly property int columns: Math.min(actions.length + 1, Math.max(1, Math.floor(((screen?.width ?? 0) - padding * 2) / cell)))
    readonly property var position: Clip.placement(request?.x ?? 0, request?.y ?? 0, !!request?.below,
        implicitWidth, implicitHeight, screen?.width ?? 0, screen?.height ?? 0, Style.space(14))

    visible: actions.length > 0
    anchors { left: true; top: true }
    margins.left: position.left
    margins.top: position.top
    implicitWidth: columns * cell + 2 * padding
    implicitHeight: Math.ceil((actions.length + 1) / columns) * cell + 2 * padding + tail
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "luna-clip"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    mask: Region { item: face }
    color: "transparent"

    function dispatch(action, serial) {
        Hyprland.dispatch('function() if hl.plugin.luna and hl.plugin.luna.selection then hl.plugin.luna.selection("'
            + action + '",' + serial + ') end end')
    }

    function dismiss(action = "dismiss") {
        if (request && action) dispatch(action, request.serial)
        delay.stop()
        timeout.stop()
        expiry.stop()
        reader.active = false
        tip.dismiss()
        cursor = -1
        result = null
        request = null
    }

    function show(fields) {
        localAction.cancel()
        dismiss("")
        const [, , serial, output, windowId, x, y, below, keyboard, selection, clipboard, field, terminal, pid] = fields
        if (!/^\d+$/.test(serial)) return
        const target = Quickshell.screens.find(item => item.name === output)
        if (!target || windowId !== address || Clip.blocked(options, app) || (keyboard !== "true" && !options.automatic)) {
            dispatch("dismiss", serial)
            return
        }
        screen = target
        request = {serial, revision: Date.now() + "-" + serial,
            x: Number(x), y: Number(y), below: below === "true", keyboard: keyboard === "true",
            selection: selection === "true", clipboard: clipboard === "true", field: field === "true",
            terminal: terminal === "true", app, pid: Number(pid)}
        delay.restart()
    }

    function accept(query, reply) {
        if (request !== query) return
        timeout.stop()
        if (typeof reply?.text === "string") result = reply
        if (!actions.length) {
            if (query.keyboard) notify("clip.unavailable")
            dismiss()
            return
        }
        cursor = query.keyboard ? 0 : -1
        if (!hover.hovered) expiry.restart()
    }

    function notify(key) {
        Util.execArgv(["omarchy-notification-send", strings.t("clipTab"), strings.t(key)])
    }

    function control(data) {
        if (data.selection === "show") {
            localAction.cancel()
            dismiss("")
            dispatch("show", 0)
            return {requested: "show"}
        }
        if (data.selection === "list")
            return visible ? {items: actions.concat("settings"), revision: request.revision} : {items: []}
        if (data.selection === "result")
            return data.revision === localAction.revision ? localAction.status : {error: "cancelled"}
        if (!visible || !request || data.revision !== request.revision) return {error: "conflict"}
        if (data.selection === "dismiss") {
            dismiss()
            return {dismissed: true}
        }
        if (data.selection !== "invoke" || data.confirm !== true) return {error: "permission"}
        return invoke(data.id)
    }

    function invoke(id) {
        if (!visible || !request || !result || (id !== "settings" && !actions.includes(id)))
            return {error: "unavailable"}
        const value = result
        const revision = request.revision
        const output = screen.name
        if (id === "cut" || id === "paste") {
            dismiss(id === "paste" && value.terminal ? "terminalPaste" : id)
            return {requested: id}
        }
        dismiss()
        const program = Clip.program(id)
        if (program) {
            localAction.start(revision, program, value.text)
            return localAction.status
        }
        if (id === "settings") settings(output)
        else if (id === "folder") Util.execArgv([explorer, "--", value.folder])
        else if (["copy", "upper", "lower", "join"].includes(id)) Quickshell.clipboardText = Clip.copied(id, value.text)
        else if (!Qt.openUrlExternally(Clip.url(id, options, value, strings.language))) {
            notify("clip.failed")
            return {error: "failed"}
        }
        return {requested: id}
    }

    SelectionAction {
        id: localAction
        onCopied: text => Quickshell.clipboardText = text
        onFailed: reason => bar.notify(reason === "timeout" ? "clip.localTimeout" :
                                      reason === "unavailable" ? "clip.localUnavailable" : "clip.localFailed")
    }
    Connections {
        target: localAction.active ? Quickshell : null
        function onClipboardTextChanged() { localAction.cancel() }
    }
    function invalidate() {
        localAction.cancel()
        if (request) dismiss()
    }
    onAddressChanged: invalidate()
    onOptionsChanged: invalidate()
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (["workspace", "movewindow", "fullscreen", "configreloaded", "monitorremoved"].includes(event.name)) {
                bar.invalidate()
                return
            }
            if (event.name !== "custom" || !event.data.startsWith("luna-clip,")) return
            const fields = event.data.split(",")
            const action = fields[1]
            if (action === "show") bar.show(fields)
            else if (action === "hide") bar.dismiss("")
            else if (bar.visible && bar.request?.keyboard && fields[2] === bar.request.serial) {
                if (action === "accept") bar.invoke(bar.actions[bar.cursor] ?? "settings")
                else {
                    const back = action === "previous" || action === (I18n.rightToLeft ? "right" : "left")
                    const count = bar.actions.length + 1
                    bar.cursor = (bar.cursor + (back ? -1 : 1) + count) % count
                    if (!hover.hovered) expiry.restart()
                }
            }
        }
    }

    Timer { id: delay; interval: bar.request?.keyboard ? 0 : 60; onTriggered: reader.active = true }
    Timer { id: timeout; interval: 1500; onTriggered: bar.accept(bar.request, null) }
    Timer {
        id: expiry
        interval: bar.request?.keyboard ? 12000 : 5500
        onTriggered: bar.dismiss()
    }
    Loader {
        id: reader
        active: false
        sourceComponent: Process {
            id: worker
            property var query
            command: Helper.command(Qt.resolvedUrl("selection.py"))
            stdinEnabled: true
            Component.onCompleted: {
                query = bar.request
                timeout.restart()
                running = true
            }
            onStarted: write(JSON.stringify(query) + "\n")
            stdout: StdioCollector {
                waitForEnd: true
                onStreamFinished: {
                    let reply = null
                    if (text) Helper.readLine(text, "Luna selection", data => reply = data)
                    bar.accept(worker.query, reply)
                }
            }
        }
    }
    TipWindow { id: tip; screen: bar.screen; locked: !bar.visible }

    Rectangle {
        id: face
        y: bar.position.below ? bar.tail : 0
        width: bar.implicitWidth
        height: bar.implicitHeight - bar.tail
        radius: Style.space(7)
        border.color: K1.ink
        gradient: Gradient {
            GradientStop { position: 0; color: K1.titleGlint }
            GradientStop { position: 0.35; color: K1.titleLight }
            GradientStop { position: 1; color: K1.titleEdge }
        }
        Rectangle {
            width: bar.tail * 2
            height: width
            x: bar.position.tip - bar.tail
            y: bar.position.below ? -bar.tail + 3 : face.height - bar.tail - 3
            rotation: 45
            color: bar.position.below ? K1.titleGlint : K1.titleEdge
            border.color: face.border.color
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: Math.max(2, face.radius - 2)
            border.color: K1.paper
            gradient: Gradient {
                GradientStop { position: 0; color: K1.paper }
                GradientStop { position: 1; color: K1.dialog }
            }
        }
        HoverHandler {
            id: hover
            onHoveredChanged: {
                if (bar.visible && !hovered) expiry.restart()
                else expiry.stop()
            }
        }
        Grid {
            x: bar.padding
            y: bar.padding
            columns: bar.columns
            layoutDirection: I18n.rightToLeft ? Qt.RightToLeft : Qt.LeftToRight
            Repeater {
                model: bar.visible ? bar.actions.concat("settings") : []
                delegate: AbstractButton {
                    id: button
                    required property string modelData
                    required property int index
                    readonly property bool selected: bar.cursor === index
                    readonly property bool highlight: hovered || selected
                    width: bar.cell
                    height: bar.cell
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    text: Clip.title(modelData, bar.options, bar.strings)
                    Accessible.name: text
                    Accessible.focused: selected
                    onClicked: bar.invoke(modelData)
                    onHighlightChanged: {
                        if (!highlight) tip.dismiss(button)
                        else {
                            const above = !bar.position.below && bar.position.top > Style.space(36)
                            tip.showAt(button, () => button.text, bar.position.left + x + width / 2,
                                bar.position.top + (above ? -3 : bar.implicitHeight + 3), above)
                        }
                    }
                    background: Rectangle {
                        radius: Style.space(3)
                        border.color: button.highlight || button.down ? K1.focus : "transparent"
                        color: button.down ? K1.active : button.highlight ? K1.mark : "transparent"
                        Rectangle {
                            visible: button.modelData === "settings" && !button.highlight
                            width: 1
                            height: parent.height * 0.65
                            anchors.verticalCenter: parent.verticalCenter
                            x: I18n.rightToLeft ? parent.width - 1 : 0
                            color: K1.warmRule
                        }
                    }
                    contentItem: Item {
                        Image {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: button.down ? 1 : 0
                            width: Style.space(22)
                            height: width
                            mipmap: true
                            source: Clip.icons[button.modelData] ?? ""
                        }
                        Text {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: button.down ? 1 : 0
                            textFormat: Text.PlainText
                            text: Clip.icons[button.modelData] ? "" : Clip.glyph(button.modelData, bar.options)
                            font.family: Style.font.family
                            font.pixelSize: Style.space(button.modelData === "translate" ? K1.body : K1.heading)
                            font.bold: true
                            color: K1.link
                        }
                    }
                }
            }
        }
    }
}
