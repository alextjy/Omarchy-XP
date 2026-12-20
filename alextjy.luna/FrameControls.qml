pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons
import "TouchOptions.js" as Touch

PanelWindow {
    id: menu
    required property var strings
    required property var preferences
    required property bool locked
    property string address: ""
    property point origin: Qt.point(0, 0)
    property bool maximized: false
    property bool minimizable: false
    property bool resizable: false
    property bool movable: false
    property bool minimized: false
    property bool snapped: false

    visible: !locked && context.depth > 0
    color: "transparent"
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "luna-window-menu"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
    onLockedChanged: if (locked) dismiss()

    function dismiss() {
        context.trim(0)
        outside.pendingKey = 0
        iconClick.stop()
        tip.dismiss()
        address = ""
    }

    function invoke(action) {
        const target = address
        dismiss()
        if (!/^[0-9a-f]+$/.test(target)) return
        Hyprland.dispatch(`function() if hl.plugin.luna then hl.plugin.luna.action("${target}", "${action}") end end`)
    }

    function rows(route) {
        function row(id, key, disabled, glyph) {
            const label = strings.t(id)
            return {id, label: strings.baseLanguage === "zh" ? label + "(" + key + ")" : label,
                disabled, glyph, bold: id === "close", accelerator: key.toLowerCase(), hint: id === "close" ? "Alt+F4" : ""}
        }
        if (route === "snap") {
            const cells = ["topLeft", "topHalf", "topRight", "leftHalf", "centerWindow", "rightHalf",
                           "bottomLeft", "bottomHalf", "bottomRight"]
            const icons = [4, 2, 5, 0, 9, 1, 6, 3, 7]
            return cells.map((id, index) => {
                const key = "789456123"[index]
                return {id, label: strings.t(id), accelerator: key, hint: key, snapIcon: icons[index],
                        disabled: !resizable && id !== "centerWindow"}
            })
        }
        return [
            row("restore", "R", !maximized && !minimized && !snapped, 2),
            row("move", "M", maximized || minimized || !movable),
            row("size", "S", maximized || minimized || !movable || !resizable),
            Object.assign(row("snap", "P", !minimized && !movable), {submenu: "snap"}),
            row("minimize", "N", minimized || !minimizable, 3),
            row("maximize", "X", maximized || !resizable, 1),
            {separator: true},
            row("close", "C", false, 0)
        ]
    }

    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "closewindow" && event.data === menu.address) {
                menu.dismiss()
                return
            }
            if (event.name !== "custom") return
            if (event.data.startsWith("luna-touch-preview,")) {
                const [, index, output, x, y, revision] = event.data.split(",")
                tip.dismiss(menu.preferences)
                if (menu.locked || context.depth || output !== menu.screen?.name ||
                    !menu.preferences.touchEnabled || !menu.preferences.touchPreview) return
                const rule = menu.preferences.touchRule(index, revision)
                if (rule)
                    tip.showGesture(menu.preferences, Touch.actionName(rule, menu.strings, DesktopEntries), Number(x), Number(y))
                return
            }
            if (!event.data.startsWith("luna-frame,")) return
            const [, action, output, address, x, y, maximized, minimizable, resizable, movable, minimized, snapped] = event.data.split(",")
            if (context.depth && !["menu", "icon", "task"].includes(action)) return
            menu.dismiss()
            if (menu.locked || output !== menu.screen?.name || !/^[0-9a-f]+$/.test(address)) return
            menu.address = address
            menu.origin = Qt.point(Number(x), Number(y))
            if (action === "menu" || action === "icon" || action === "task") {
                menu.maximized = maximized === "true"
                menu.minimizable = minimizable === "true"
                menu.resizable = resizable === "true"
                menu.movable = movable === "true"
                menu.minimized = minimized === "true"
                menu.snapped = snapped === "true"
                if (action === "icon") iconClick.restart()
                context.show(0, action === "task" ? "task" : "window",
                    Math.max(0, menu.origin.x), menu.origin.y, menu.origin.x)
                outside.forceActiveFocus()
            } else if (["minimize", "maximize", "restore", "close"].includes(action)) {
                tip.showAt(menu, menu.strings.t(action), menu.origin.x + 8, menu.origin.y + 19)
            }
        }
    }

    // The first click opens the menu immediately. Its surface receives the
    // second click of a double-click on the title icon.
    Timer { id: iconClick; interval: 400 }
    MenuBackdrop {
        id: outside
        property int pendingKey: 0
        property string pendingAction: ""
        panel: menu
        focus: true
        onOutsidePress: event => {
            if (event?.button === Qt.LeftButton && iconClick.running
                    && event.x >= menu.origin.x + 2 && event.x < menu.origin.x + 18
                    && event.y >= menu.origin.y - 22 && event.y < menu.origin.y - 6)
                menu.invoke("close")
            else {
                focusBehind()
                menu.dismiss()
            }
        }
        Keys.onPressed: event => {
            const modified = event.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier)
            const row = !modified && context.depth === 1 && menu.rows("window").find(item => item.accelerator === event.text.toLowerCase())
            if (event.key === Qt.Key_Escape && context.depth === 1) menu.dismiss()
            else if (event.key === Qt.Key_F4 && (event.modifiers & Qt.AltModifier)) menu.invoke("close")
            else if (modified) return
            // Hyprland ends a drag when the initiating key is released.
            // Start Move/Size only after it has processed that release.
            else if ((row && !row.disabled && (row.id === "move" || row.id === "size"))
                     || [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(event.key)) {
                pendingKey = event.key
                pendingAction = row?.id ?? ""
            } else if (row && !row.disabled && !row.submenu) menu.invoke(row.id)
            else if (!context.handleKey(event)) return
            event.accepted = true
        }
        Keys.onReleased: event => {
            if (event.isAutoRepeat || event.key !== pendingKey) return
            pendingKey = 0
            if (pendingAction) menu.invoke(pendingAction)
            else context.handleKey(event)
            event.accepted = true
        }
    }
    SelectionFade { id: selection; screen: menu.screen; locked: menu.locked }
    Cascade {
        id: context
        strings: menu.strings
        anchors.fill: parent
        rowsFor: menu.rows
        onPicked: (row, bounds) => {
            selection.play(row, bounds)
            menu.invoke(row.id)
        }
    }

    TipWindow {
        id: tip
        screen: menu.screen
        locked: menu.locked
    }
}
