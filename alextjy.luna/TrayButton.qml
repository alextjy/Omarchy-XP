pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell
import qs.Commons
import qs.Ui

// Keep Omarchy's pinned items, icon menus, drag targets and plugin popouts.
// Use the native drawer's own slot, so it still measures its reveal correctly.
Item {
    id: button
    required property TipWindow tooltip
    required property var tray
    required property var strings
    required property bool locked
    required property bool autoHide

    function chevron(item) {
        if (!item) return null
        if (item instanceof BarIconButton && (item.text === "\uf053" || item.text === "\uf054")) return item
        for (const child of item.children) {
            const icon = chevron(child)
            if (icon) return icon
        }
        return null
    }

    readonly property var original: chevron(tray)
    readonly property var area: original?.parent ?? null
    property var hover: null
    onAreaChanged: {
        hover = area?.data.find(child => child instanceof HoverHandler && child !== overDrawer) ?? null
    }
    readonly property bool expanded: tray?.drawerOpen ?? false
    readonly property string tip: strings.t(expanded ? "hideIcons" : "showHiddenIcons")
    onVisibleChanged: if (!visible) tooltip.dismiss(button)
    visible: !!original && !!area && !!tray?.hasDrawer && !locked
    z: 5
    width: original?.width ?? 0
    height: original?.height ?? 0
    x: {
        let left = 0
        for (let item = original; item && item !== parent; item = item.parent) left += item.x
        return left
    }
    y: Math.round((parent.height - height) / 2)
    Accessible.role: Accessible.Button
    Accessible.name: tip
    Accessible.expandable: true
    Accessible.expanded: button.expanded
    Accessible.onPressAction: if (visible && enabled && !locked) toggle()
    Accessible.onToggleAction: if (visible && enabled && !locked) toggle()

    // The shell owns both the pinned and the collapsible tray delegates.
    function icons(item, result) {
        if (!item) return
        if (typeof item.displayMenu === "function" && item.modelData) {
            result.push(item)
            return
        }
        for (const child of item.children) icons(child, result)
    }

    Instantiator {
        model: ScriptModel {
            readonly property var items: {
                const result = []
                if (!button.locked) button.icons(button.tray, result)
                return result
            }
            function sync() { values = items }
            onItemsChanged: Qt.callLater(sync)
        }
        delegate: Item {
            required property var modelData
            readonly property var app: modelData?.modelData
            parent: modelData
            anchors.fill: parent
            visible: !!app && !button.locked && (button.expanded || !!button.tray?.pinnedItems?.includes(app))
            Accessible.role: Accessible.Button
            Accessible.name: app?.tooltipTitle || app?.title || app?.id || ""
            Accessible.ignored: !visible
            Accessible.onPressAction: {
                if (!visible || !enabled || !app) return
                if (app.onlyMenu) modelData.displayMenu(Qt.point(width / 2, height / 2))
                else app.activate()
            }
        }
    }

    Binding { target: button.hover; property: "enabled"; value: false }
    Binding { target: button.original; property: "visible"; value: false }

    // A zero-width clip alone can leave plugin glyphs over the clock on
    // the software renderer. Keep measuring the drawer while it is hidden.
    Binding {
        target: button.tray?.sectionHost ?? null
        property: "opacity"
        value: button.tray?.revealProgress > 0 ? 1 : 0
    }

    // The recorded XP chevron moved by one icon between two 10 fps frames.
    // Keep the drawer's own geometry and interruptible direction changes.
    property var reveal: null
    function findAnimation() {
        reveal = tray?.data.find(item => item instanceof NumberAnimation &&
            item.target === tray && item.property === "revealProgress") ?? null
    }
    Component.onCompleted: findAnimation()
    Connections {
        target: button.reveal
        function onRunningChanged() {
            const animation = button.reveal
            if (animation?.running && animation.duration > 100) {
                animation.stop()
                animation.duration = Style.duration(100)
                animation.start()
            }
        }
    }
    Binding { target: button.reveal; property: "easing.type"; value: Easing.Linear }

    function toggle() {
        if (!tray) return
        tooltip.dismiss(button)
        const open = !expanded
        if (tray.managePopupOpen || tray.trayMenuOpen) tray.close()
        tray.expanded = open
    }
    onLockedChanged: if (locked && tray) tray.expanded = false
    onTrayChanged: {
        if (tray) tray.expanded = false
        findAnimation()
    }
    Component.onDestruction: if (tray) tray.expanded = false

    // Keep the drawer open while interacting with its contents. Omarchy's
    // own holdOpen also covers context menus and moving a plugin into it.
    HoverHandler {
        id: overDrawer
        parent: button.area
    }
    Timer {
        interval: 1000
        running: button.autoHide && !!button.tray?.expanded && !button.tray?.holdOpen
            && !overDrawer.hovered && !mouse.containsMouse
        onTriggered: if (button.tray) button.tray.expanded = false
    }
    Image {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: Style.space(1)
        width: Style.space(19)
        height: Style.space(20)
        smooth: false
        source: button.expanded ? "art/tray-collapse.png" : "art/tray-expand.png"
        sourceClipRect: Qt.rect(0, mouse.containsPress ? 40 : mouse.containsMouse ? 20 : 0, 19, 20)
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        preventStealing: true
        onEntered: if (!pressed && !button.tray?.holdOpen) button.tooltip.showButton(button, button.tip)
        onExited: button.tooltip.dismiss(button)
        onPressed: button.tooltip.dismiss(button)
        onClicked: event => {
            if (event.button === Qt.LeftButton) button.toggle()
            else if (button.tray) button.tray.managePopupOpen = !button.tray.managePopupOpen
        }
    }
}
