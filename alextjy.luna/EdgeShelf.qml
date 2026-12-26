pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "ShelfOptions.js" as Shelf

PanelWindow {
    id: window
    required property var options
    required property var strings
    required property var locations
    required property var clipboard
    required property bool blocked
    signal settings()

    readonly property string edge: options.edge
    readonly property bool vertical: edge === "left" || edge === "right"
    readonly property int direction: edge === "left" || edge === "top" ? -1 : 1
    readonly property int corner: Style.space(14)
    property bool opened: false
    property bool pinned: false
    property bool engaged: false
    property bool keyboard: false
    property bool openedByAction: false
    property bool awaitExit: false
    property bool desktopTarget: false
    property string target: ""
    property ShelfPanel panel: null
    readonly property bool inside: edgeHover.hovered || panelHover.hovered || drops.containsDrag || desktopTarget

    visible: options.enabled && !blocked
    color: "transparent"
    // Only a pinned shelf reserves space in the compositor's work area.
    exclusionMode: pinned ? ExclusionMode.Normal : ExclusionMode.Ignore
    exclusiveZone: pinned ? (vertical ? implicitWidth : implicitHeight) : 0
    WlrLayershell.namespace: "luna-shelf"
    WlrLayershell.layer: WlrLayer.Overlay
    // Hyprland can give an OnDemand layer focus on pointer entry. Request it
    // only on a press or an explicit keyboard invocation.
    readonly property bool hyprland: !!Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE")
    WlrLayershell.keyboardFocus: !opened || (hyprland && !engaged) ? WlrKeyboardFocus.None
        : prime.running ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.OnDemand
    anchors { left: window.edge !== "right"; right: window.edge !== "left"
        top: window.edge !== "bottom"; bottom: window.edge !== "top" }
    implicitWidth: vertical ? Math.min(Style.space(412), screen?.width ?? 0) : 0
    implicitHeight: {
        if (vertical) return 0
        const available = screen?.height ?? 0
        const docked = Math.max(Style.space(135), Math.round(available * 0.41), available - Style.space(396))
        return Math.min(Style.space(K1.shelfHeight), available, pinned ? docked : available)
    }
    mask: Region {
        item: trigger
        Region { item: window.opened ? surface : null }
    }

    function reveal() {
        if (!visible || opened) return
        // A failed save or a long file copy can outlive a change of location.
        // Only resume a retained sheet with its original directory and panes.
        panel = surface.children.find(sheet => sheet instanceof ShelfPanel && sheet.session.root === options.root
            && sheet.items.join() === options.items.join()) ?? sheetComponent.createObject(surface, {session: options})
        opened = true
    }

    function engage() {
        if (engaged || !opened) return
        if (hyprland || keyboard) prime.restart()
        engaged = true
    }

    function dismiss() {
        awaitExit = edgeHover.hovered
        opened = false
        openedByAction = false
        pinned = false
        keyboard = false
        engaged = false
        endDesktopDrag()
        prime.stop()
        dwell.stop()
    }

    function toggle() {
        if (opened) dismiss()
        else {
            reveal()
            keyboard = opened
            engage()
            surface.forceActiveFocus()
        }
    }

    function receiveFiles(paths) {
        panel?.deliver("files", paths)
    }

    // Desktop icons have an existing pointer grab, so they cannot deliver
    // Wayland drag events. Route their coordinates through the same shelf.
    function desktopDrag(x, y) {
        if (!options.items.includes("files")) return false
        // The desktop work area ends above the taskbar. The input grab still
        // reports motion through that strip up to the actual screen boundary.
        const w = screen.width
        const h = screen.height
        const at = vertical ? y : x
        const distance = edge === "top" ? y : edge === "bottom" ? h - y : edge === "left" ? x : w - x
        if (distance <= 3 && at >= corner && at < (vertical ? h : w) - corner) reveal()
        const start = vertical ? surface.y : surface.x
        desktopTarget = opened && at >= start && at < start + (vertical ? surface.height : surface.width)
            && distance <= (vertical ? surface.width : surface.height)
        target = desktopTarget ? "files" : ""
        return desktopTarget
    }

    function endDesktopDrag() {
        desktopTarget = false
        target = ""
    }

    onVisibleChanged: if (!visible) dismiss()
    onInsideChanged: if (inside) openedByAction = false
    onEdgeChanged: dismiss()
    Timer { id: prime; interval: 100 }
    Timer {
        id: dwell
        interval: window.options.delay
        running: window.visible && edgeHover.hovered && !window.awaitExit && !window.opened && !drops.containsDrag
        onTriggered: window.reveal()
    }
    Timer {
        // A screen reader can open the shelf without moving the pointer or
        // getting keyboard focus. Allow time to read and act on the new tree.
        interval: window.openedByAction ? 15000 : 320
        running: window.opened && !window.inside && !window.pinned && !press.active
            && !(window.engaged && (prime.running || surface.Window.active) && (window.keyboard || window.panel?.editing))
        onTriggered: window.dismiss()
    }
    Item {
        id: trigger
        Accessible.role: Accessible.Button
        Accessible.name: window.strings.t("shelfTab")
        Accessible.ignored: !window.visible || window.opened
        Accessible.onPressAction: {
            if (!window.visible || window.opened) return
            window.toggle()
            window.openedByAction = window.opened && !window.inside
        }
        z: 2
        width: window.vertical ? 2 : parent.width - 2 * window.corner
        height: window.vertical ? parent.height - 2 * window.corner : 2
        x: window.vertical ? (window.edge === "right" ? parent.width - width : 0) : window.corner
        y: window.vertical ? window.corner : (window.edge === "bottom" ? parent.height - height : 0)
        HoverHandler {
            id: edgeHover
            onHoveredChanged: if (!hovered) window.awaitExit = false
        }
        TapHandler { onTapped: window.reveal() }
    }

    Item {
        id: surface
        anchors.fill: parent
        visible: window.opened || slide.progress > 0
        PanelSlide {
            id: slide
            opened: window.opened
            suspended: !window.visible
        }
        Keys.onEscapePressed: window.dismiss()
        Window.onActiveChanged: if (!Window.active && !prime.running) window.engaged = false

        HoverHandler { id: panelHover }
        // Hyprland releases held buttons when an exclusive layer takes focus.
        // Observe the release passively so selection and drags can finish.
        Item {
            anchors.fill: parent
            z: 1
            PointHandler {
                id: press
                onActiveChanged: if (!active && parent.contains(point.position)) window.engage()
            }
        }
    }

    Component {
        id: sheetComponent
        ShelfPanel {
            id: sheet
            host: window
            visible: window.panel === sheet
            width: surface.width
            height: surface.height
            x: window.vertical ? window.direction * (1 - slide.progress) * width : 0
            y: window.vertical ? 0 : window.direction * (1 - slide.progress) * height
            Timer {
                interval: 50
                running: !sheet.pending && (window.panel !== sheet || (!window.opened && slide.progress === 0))
                onTriggered: {
                    if (window.panel === sheet) window.panel = null
                    sheet.destroy()
                }
            }
        }
    }

    DropArea {
        id: drops
        z: 3
        anchors.fill: parent
        function route(drag) {
            if (!(drag.supportedActions & Qt.CopyAction) || !(drag.hasText || drag.hasUrls)) {
                drag.accepted = false
                return
            }
            window.reveal()
            if (!window.opened || !window.panel) {
                drag.accepted = false
                return
            }
            const hit = window.panel.kindAt(drag.x - surface.x, drag.y - surface.y)
            window.target = Shelf.target(window.panel.items, hit, drag.hasUrls)
            if (!window.target && drag.hasText) window.target = Shelf.target(window.panel.items, hit, false)
            if (window.target) drag.accept(Qt.CopyAction)
            else drag.accepted = false
        }
        onEntered: drag => route(drag)
        onPositionChanged: drag => route(drag)
        onExited: window.target = ""
        onDropped: drop => {
            if (!window.opened || !window.panel) {
                drop.accepted = false
                return
            }
            const urls = drop.hasUrls ? Array.from(drop.urls, String) : []
            const paths = Shelf.localPaths(urls)
            const local = urls.some(url => url.startsWith("file:"))
            const text = local ? "" : drop.text || urls.join("\n")
            const hit = window.panel.kindAt(drop.x - surface.x, drop.y - surface.y)
            const kind = Shelf.target(window.panel.items, hit, local)
            window.target = ""
            if (!kind || !(drop.supportedActions & Qt.CopyAction) || !(paths.length || text.trim())) {
                drop.accepted = false
                if (drop.hasUrls && !urls.length) window.panel.dropFailed()
                return
            }
            drop.accept(Qt.CopyAction)
            window.panel.deliver(kind, local ? paths : text)
        }
    }
}
