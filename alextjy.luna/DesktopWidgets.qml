pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Hyprland
import Quickshell.Services.Mpris
import Quickshell.Services.UPower
import qs.Commons
import "widgets"
import "WidgetLayout.js" as Layout
import "WidgetSources.js" as Sources
import "../k1/qml/Tokens.js" as K1

Item {
    id: board
    required property var service
    required property var preferences
    required property var output
    required property bool primary
    required property bool covered
    required property var grid
    signal menu(var instance, point position)
    signal configure(string key)
    readonly property var monitor: output ? Hyprland.monitorFor(output) : null
    readonly property bool awake: visible && !covered && !monitor?.activeWorkspace?.hasFullscreen
        && monitor?.lastIpcObject?.dpmsStatus !== false
    readonly property real factor: Style.spaceReal(1)
    readonly property int step: service.settings.snap ? Style.space(8) : 1
    readonly property var bounds: ({width, height})
    readonly property var obstacles: {
        if (!service.settings.avoidIcons || !grid.showing) return []
        return Object.values(grid.layout.positions).map(p => ({
            x: p.x + grid.margin - grid.scrollX, y: p.y + grid.margin,
            width: grid.cellWidth, height: grid.cellHeight
        })).filter(p => p.x < width && p.x + p.width > 0)
    }
    visible: service.showing
    readonly property var entries: service.instances.filter(item =>
        !item.hidden && Layout.output(item, service.outputs, output?.name, primary)
        && service.find(item.id) && !service.find(item.id).broken)
    readonly property var positions: Layout.arrange(entries, bounds, obstacles, factor, step)
    function localEnabled(item) {
        return awake && service.settings.localData && !!item && item.localData !== false
    }
    readonly property var subscriptions: entries.filter(item => localEnabled(item))
        .reduce((names, item) => names.concat(Sources.subscriptions(service.find(item.id))), [])
    readonly property bool gpu: subscriptions.includes("gpu")
    readonly property bool metrics: gpu || subscriptions.includes("system") || subscriptions.includes("network")
    readonly property var player: subscriptions.includes("media")
        ? Mpris.players.values.find(p => p.isPlaying) ?? Mpris.players.values[0] ?? null : null
    readonly property var battery: subscriptions.includes("battery") ? UPower.displayDevice : null
    readonly property bool onBattery: UPower.onBattery
    readonly property var clocks: entries.filter(item => {
        const spec = service.find(item.id)
        return !spec?.isolated && ["digital-clock", "analog-clock", "calendar", "countdown", "custom"].includes(spec?.template)
    })
    readonly property bool seconds: clocks.some(item => {
        const kind = service.find(item.id)?.template
        return kind === "countdown" ? !!item.options.deadline : kind !== "calendar" && item.options.seconds !== false
    })
    property date now: new Date()
    Timer {
        running: board.awake && !!board.clocks.length
        triggeredOnStart: true
        repeat: true
        interval: board.seconds ? 1000 : Math.max(250, 60000 - (board.now.getTime() % 60000))
        onTriggered: board.now = new Date()
    }

    // Keep editors and their input method alive while unrelated instances change.
    ListModel { id: keys }
    function reconcile() {
        const wanted = entries.map(item => item.key)
        for (let n = keys.count - 1; n >= 0; --n)
            if (!wanted.includes(keys.get(n).uid)) keys.remove(n)
        for (const uid of wanted) {
            let present = false
            for (let n = 0; n < keys.count; ++n)
                if (keys.get(n).uid === uid) present = true
            if (!present) keys.append({uid})
        }
    }
    onEntriesChanged: Qt.callLater(reconcile)
    Component.onCompleted: reconcile()

    Repeater {
        model: keys
        delegate: FocusScope {
            id: frame
            required property string uid
            readonly property var item: board.entries.find(entry => entry.key === uid)
            readonly property var spec: board.service.find(item?.id)
            readonly property var names: Sources.subscriptions(spec)
            readonly property bool localEnabled: board.localEnabled(item)
            readonly property var localValues: localEnabled && spec?.template === "custom"
                ? Sources.values(names, board) : ({})
            readonly property var point: board.positions[uid]
            readonly property bool movable: !board.service.settings.locked && !item?.locked
            readonly property bool editing: board.service.editing && movable
            readonly property bool resizing: !!gesture?.resize
            property var gesture: null
            property var draft: null
            property string month: Qt.formatDate(board.now, "yyyy-MM")
            readonly property var rect: draft ?? point
            visible: !!item && !!spec && !!rect
            x: rect?.x ?? 0
            y: rect?.y ?? 0
            width: rect?.width ?? 0
            height: rect?.height ?? 0
            z: gesture ? 5 : activeFocus ? 1 : 0
            activeFocusOnTab: editing
            Accessible.role: Accessible.Grouping
            Accessible.name: board.service.title(spec)
            onMovableChanged: if (!movable) cancel()
            onVisibleChanged: if (!visible) cancel()

            function cancel() {
                gesture = null
                draft = null
            }
            function start(area, mouse, resize) {
                if (!movable) return
                forceActiveFocus(Qt.MouseFocusReason)
                gesture = {resize, point, press: area.mapToItem(board, mouse.x, mouse.y)}
            }
            function change(dx, dy, resize, initial) {
                const min = spec.minimumSize
                const w = resize ? Math.max(min[0] * board.factor,
                    Math.round((initial.width + dx) / board.step) * board.step) : initial.width
                const h = resize ? Math.max(min[1] * board.factor,
                    Math.round((initial.height + dy) / board.step) * board.step) : initial.height
                draft = Layout.constrained(initial.x + (resize ? 0 : dx), initial.y + (resize ? 0 : dy),
                    Math.min(w, board.width), Math.min(h, board.height), board.bounds, board.step)
            }
            function move(area, mouse) {
                if (!gesture) return
                const position = area.mapToItem(board, mouse.x, mouse.y)
                change(position.x - gesture.press.x, position.y - gesture.press.y, resizing, gesture.point)
            }
            function commit(resize) {
                if (draft && movable) {
                    const others = Object.keys(board.positions).filter(id => id !== uid).map(id => board.positions[id])
                    const next = Layout.available(draft, board.bounds, board.obstacles.concat(others), board.step)
                    const changes = {position: [Math.round(next.x / board.factor), Math.round(next.y / board.factor)]}
                    if (resize) changes.size = [Math.max(spec.minimumSize[0], Math.round(next.width / board.factor)),
                        Math.max(spec.minimumSize[1], Math.round(next.height / board.factor))]
                    board.service.patch(uid, changes)
                }
                cancel()
            }
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && event.modifiers & Qt.ShiftModifier))
                    board.menu(item, Qt.point(x + 10, y + 10))
                else if (event.key === Qt.Key_Escape && (gesture || editing)) {
                    if (gesture) cancel()
                    else board.service.editing = false
                } else if (editing && event.key === Qt.Key_Return) board.configure(uid)
                else if (editing && [Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right].includes(event.key)) {
                    const resize = !!(event.modifiers & Qt.ShiftModifier) && spec.resizable !== false
                    const unit = Math.max(board.step, Style.space(8))
                    change(event.key === Qt.Key_Right ? unit : event.key === Qt.Key_Left ? -unit : 0,
                        event.key === Qt.Key_Down ? unit : event.key === Qt.Key_Up ? -unit : 0, resize, point)
                    commit(resize)
                } else return
                event.accepted = true
            }
            MouseArea {
                anchors.fill: parent
                onPressed: frame.forceActiveFocus(Qt.MouseFocusReason)
            }
            WidgetRequest {
                id: request
                active: frame.visible && board.awake
                service: board.service
                instance: frame.item ?? ({})
                spec: frame.spec ?? ({})
                month: frame.month
                snapshot: frame.localValues
            }
            Loader {
                anchors.fill: parent
                active: !!frame.item && !!frame.spec && !!board.service.settings.enabled
                property string generation: frame.item?.generation ?? ""
                onGenerationChanged: {
                    sourceComponent = null
                    sourceComponent = card
                }
                sourceComponent: Component {
                    id: card
                    WidgetCard {
                        spec: frame.spec ?? ({})
                        options: frame.item?.options ?? ({})
                        fontFamily: Style.font.family
                        active: board.awake
                        scaleFactor: board.factor
                        opacity: (frame.item?.opacity ?? board.service.settings.opacity ?? 100) / 100
                        language: board.service.strings.language
                        strings: board.service.strings
                        appearance: frame.item?.style || spec.style || board.service.settings.style || "classic"
                        reading: frame.localEnabled && frame.names.some(s => s === "system" || s === "gpu")
                            ? board.preferences.resourceData : ({})
                        player: frame.localEnabled && frame.names.includes("media") ? board.player : null
                        now: board.now
                        sources: spec.source ? Sources.merge(request.result.sources, frame.names,
                            frame.localEnabled, frame.localValues) : ({})
                        payload: request.result.payload ?? request.result
                        onSave: changes => board.service.patch(frame.uid, {options: changes})
                        onAction: name => {
                            if (name === "settings") board.configure(frame.uid)
                            else if (name === "openResourceViewer") board.preferences.showResourceViewer()
                            else if (name.startsWith("month:")) frame.month = name.slice(6)
                        }
                    }
                }
            }
            Rectangle {
                visible: frame.editing
                anchors.fill: parent
                border.width: 2
                border.color: K1.hot
                color: Qt.alpha(K1.blue, 0.09)
                radius: 6
            }
            component Grip: MouseArea {
                property bool resize: false
                enabled: frame.movable
                preventStealing: true
                cursorShape: resize ? Qt.SizeFDiagCursor : Qt.SizeAllCursor
                onPressed: mouse => frame.start(this, mouse, resize)
                onPositionChanged: mouse => frame.move(this, mouse)
                onReleased: if (frame.gesture) frame.commit(resize)
                onCanceled: frame.cancel()
            }
            Grip {
                width: parent.width
                height: frame.editing ? parent.height : Style.space(
                    (frame.item?.style || frame.spec?.style || board.service.settings.style) === "classic" ? 25 : 7)
            }
            Grip {
                resize: true
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                visible: frame.editing && frame.spec?.resizable !== false
                width: Style.space(22)
                height: width
                Rectangle {
                    anchors.fill: parent
                    radius: 3
                    color: K1.hot
                    border.color: K1.warning
                    Text { anchors.centerIn: parent; text: "↘"; color: K1.warmInk }
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                gesturePolicy: TapHandler.ReleaseWithinBounds
                onTapped: point => board.menu(frame.item, frame.mapToItem(board, point.position))
            }
            TapHandler {
                acceptedDevices: PointerDevice.TouchScreen
                onLongPressed: board.menu(frame.item, frame.mapToItem(board, point.position))
            }
        }
    }
}
