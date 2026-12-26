pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Wayland
import qs.Commons
import "CableInfo.js" as CableInfo
import "PythonHelper.js" as Helper
import "../k1/qml/Tokens.js" as K1

PanelWindow {
    id: peek
    required property var preferences
    required property var strings
    required property bool fullscreen
    readonly property var helperCommand: Helper.command(Qt.resolvedUrl("cablepeek.py"), "python3")
    readonly property bool resident: preferences.cableResident
    readonly property var monitors: Hyprland.monitors.values.map(m => m.lastIpcObject)
    property var ports: []
    readonly property var portIds: ports.map(port => port.id)
    property var popup: null
    readonly property var selection: popup?.ids ?? []
    property bool ready: false
    readonly property bool showEmpty: popup?.mode === "empty"
    readonly property int hoverDelay: 300
    readonly property bool fromEdge: popup?.mode === "edge"
    property string feedback: ""
    readonly property var shown: selection.map(id => ports.find(p => p.id === id)).filter(p => !!p)
    readonly property bool left: (shown[0] ?? ports[0])?.side === "left"

    function dismiss() {
        timeout.stop()
        negotiation.stop()
        popup = null
        feedback = ""
    }

    function reveal(ids, byHover = false) {
        popup = {mode: !ids.length ? "empty" : byHover ? "edge" : "devices", ids}
        feedback = ""
        scroll.contentY = 0
        timeout.restart()
    }

    function accept(snapshot) {
        const change = CableInfo.popupChange(peek, snapshot)
        const pending = negotiation.running ? negotiation.ids.filter(id => snapshot.ports.some(
            p => p.id === id && CableInfo.awaitingPower(p))) : []
        if (change.negotiating.length) {
            negotiation.ids = pending.concat(change.negotiating)
            negotiation.restart()
        } else if (negotiation.running) {
            negotiation.ids = pending
            if (!pending.length) {
                negotiation.stop()
                if (change.selection.length) timeout.restart()
            }
        }
        ports = snapshot.ports
        ready = true
        if (change.reveal) reveal(change.selection)
        else if (popup && !showEmpty)
            popup = change.selection.length ? {mode: popup.mode, ids: change.selection} : null
    }

    Connections {
        target: peek.preferences
        function onShowCables() { peek.reveal(peek.portIds) }
    }
    onResidentChanged: {
        if (!ready) return
        if (resident && ports.length) reveal(portIds)
        else dismiss()
    }

    PythonStream {
        id: watcher
        command: peek.helperCommand.concat("--watch")
        stdout: SplitParser {
            onRead: line => Helper.readLine(line, "Luna cable viewer", peek.accept)
        }
        onInterrupted: {
            peek.dismiss()
            peek.ready = false
            peek.ports = []
        }
    }

    CommandProcess {
        id: eject
        property string mount: ""
        command: peek.helperCommand.concat("--eject", mount)
        function start(path) {
            if (!path || mount) return
            mount = path
            peek.feedback = "cableEjecting"
            running = true
        }
        onCompleted: (code, crashed) => {
            mount = ""
            if (peek.feedback !== "cableEjecting") return
            peek.feedback = code === 0 && !crashed ? "cableEjected" : "cableBusy"
            timeout.restart()
        }
    }

    Timer {
        id: negotiation
        property var ids: []
        interval: 2400
        onTriggered: timeout.restart()
    }
    Timer {
        id: timeout
        interval: 4000
        onTriggered: {
            if (hover.hovered || eject.mount || (peek.fromEdge && !peek.feedback)) restart()
            else if (peek.resident && peek.shown.length) peek.feedback = ""
            else peek.dismiss()
        }
    }
    Timer {
        interval: peek.hoverDelay
        running: peek.visible && peek.fromEdge && !atEdge.hovered && !hover.hovered
            && !peek.resident && !eject.mount && !peek.feedback
        onTriggered: peek.dismiss()
    }

    visible: shown.length > 0 || showEmpty || !!feedback
    onVisibleChanged: {
        if (watcher.running) watcher.write(visible ? "1" : "0")
        if (visible) appear.restart()
    }
    implicitWidth: Math.min(Style.space(392), (screen?.width ?? 420) - Style.space(16))
    readonly property int tailHeight: Style.space(18)
    implicitHeight: Math.min(Style.space(58) + content.height + tailHeight, (screen?.height ?? 600) - Style.space(90))
    anchors { left: peek.left; right: !peek.left; bottom: true }
    margins { left: Style.space(8); right: Style.space(8); bottom: Style.space(4) }
    exclusionMode: ExclusionMode.Normal
    exclusiveZone: 0
    WlrLayershell.namespace: "luna-cables"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    color: "transparent"

    // A small strip at the same screen edge recalls the connected devices.
    PanelWindow {
        id: edge
        screen: peek.screen
        visible: peek.preferences.cableEdge && (!peek.visible || peek.fromEdge)
            && peek.ports.length > 0 && !peek.fullscreen
        anchors { left: peek.left; right: !peek.left; bottom: true }
        margins.bottom: Style.space(56)
        implicitWidth: Style.space(6)
        implicitHeight: Style.space(38)
        exclusionMode: ExclusionMode.Normal
        exclusiveZone: 0
        WlrLayershell.namespace: "luna-cable-edge"
        WlrLayershell.layer: WlrLayer.Top
        color: "transparent"
        Rectangle {
            anchors.fill: parent
            radius: Style.space(3)
            color: K1.tooltip
            border.color: K1.muted
            Accessible.role: Accessible.Button
            Accessible.name: peek.strings.t("cableViewer")
            Accessible.onPressAction: if (edge.visible) peek.reveal(peek.portIds)
            HoverHandler { id: atEdge }
            Timer {
                interval: peek.hoverDelay
                running: edge.visible && !peek.visible && atEdge.hovered
                onTriggered: peek.reveal(peek.portIds, true)
            }
            TapHandler { onTapped: peek.reveal(peek.portIds) }
        }
    }

    component LabelText: Text {
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        wrapMode: Text.Wrap
        color: K1.text
    }

    Rectangle {
        anchors.fill: parent
        anchors.bottomMargin: peek.tailHeight
        Accessible.role: Accessible.Pane
        Accessible.name: peek.strings.t("cableViewer")
        Accessible.onScrollUpAction: scroll.page(-1)
        Accessible.onScrollDownAction: scroll.page(1)
        color: K1.tooltip
        border.color: K1.muted
        radius: Style.space(9)
        BalloonTail {
            width: Style.space(24)
            height: peek.tailHeight
            x: peek.left ? Style.space(30) : parent.width - width - Style.space(38)
            y: parent.height - 1
            outline: parent.border.color
            transform: Scale { origin.x: Style.space(12); xScale: peek.left ? -1 : 1 }
        }
        HoverHandler { id: hover }
        NumberAnimation on opacity {
            id: appear
            running: false
            from: 0
            to: 1
            duration: Style.duration(K1.localMs)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: K1.openCurve.concat([1, 1])
        }

        Image {
            id: icon
            x: Style.space(12)
            y: Style.space(8)
            width: Style.space(24)
            height: width
            mipmap: true
            source: "files/art/usb.png"
        }
        LabelText {
            anchors.left: icon.right
            anchors.leftMargin: Style.space(K1.gap)
            anchors.right: closeButton.left
            anchors.rightMargin: Style.space(K1.tight)
            anchors.verticalCenter: icon.verticalCenter
            maximumLineCount: 1
            elide: Text.ElideRight
            font.bold: true
            font.pixelSize: Style.font.subtitle
            text: peek.strings.t("cableViewer")
            Accessible.ignored: true
        }
        AbstractButton {
            id: closeButton
            anchors.verticalCenter: icon.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: Style.space(K1.inset)
            width: Style.space(20)
            height: width
            hoverEnabled: true
            Accessible.name: peek.strings.t("close")
            onClicked: peek.dismiss()
            background: BalloonClose { hot: closeButton.hovered; down: closeButton.down }
            LunaTip { visible: closeButton.hovered && !closeButton.pressed; text: peek.strings.t("close") }
        }

        Flickable {
            id: scroll
            anchors.top: icon.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Style.space(K1.inset)
            anchors.topMargin: Style.space(K1.gap)
            clip: true
            contentHeight: content.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                Accessible.name: peek.strings.t("cableViewer")
            }
            function page(direction) {
                contentY = Math.max(0, Math.min(contentHeight - height, contentY + direction * height))
            }

            Column {
                id: content
                width: scroll.width - (bar.visible ? bar.width + Style.space(3) : 0)
                spacing: Style.space(K1.gap)
                LabelText {
                    visible: !!peek.feedback || peek.showEmpty
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    Accessible.ignored: !visible
                    width: parent.width
                    text: peek.strings.t(peek.feedback || (peek.ready ? "cableEmpty" : "cableScanning"))
                    color: peek.feedback === "cableBusy" ? K1.warning : K1.text
                }
                Repeater {
                    model: peek.shown.length
                    delegate: Column {
                        id: group
                        Accessible.role: Accessible.Grouping
                        Accessible.name: details.heading
                        required property int index
                        readonly property var port: peek.shown[index]
                        readonly property var details: port
                            ? CableInfo.describe(port, peek.monitors, peek.strings, I18n,
                                negotiation.running && negotiation.ids.includes(port.id))
                            : {heading: "", rows: []}
                        width: content.width
                        spacing: Style.space(K1.tight)
                        Rectangle { width: group.width; height: 1; color: K1.line }
                        LabelText {
                            width: group.width
                            text: group.details.heading
                            Accessible.ignored: true
                            font.bold: true
                            color: K1.ink
                        }
                        Repeater {
                            model: group.details.rows.length
                            delegate: Item {
                                id: line
                                required property int index
                                readonly property var info: group.details.rows[index] ?? {}
                                width: group.width
                                height: Math.max(label.implicitHeight, entry.implicitHeight, remove.visible ? remove.height : 0)
                                LabelText {
                                    id: label
                                    Accessible.ignored: true
                                    width: Math.min(Style.space(100), Math.round(parent.width * 0.34))
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: K1.muted
                                    text: line.info.label ?? ""
                                }
                                LabelText {
                                    id: entry
                                    Accessible.role: line.info.warning ? Accessible.AlertMessage : Accessible.StaticText
                                    Accessible.name: [label.text, text].filter(Boolean).join(" ")
                                    anchors.left: line.info.warning ? parent.left : label.right
                                    anchors.right: remove.visible ? remove.left : parent.right
                                    anchors.rightMargin: remove.visible ? Style.space(K1.gap) : 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: line.info.text ?? ""
                                    color: line.info.warning ? K1.warning : K1.text
                                }
                                Loader {
                                    id: remove
                                    active: !!line.info.mount
                                    visible: active
                                    anchors.right: parent.right
                                    sourceComponent: LunaButton {
                                        enabled: !eject.mount
                                        text: peek.strings.t("cableEject")
                                        Accessible.description: entry.text
                                        onClicked: eject.start(line.info.mount)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
