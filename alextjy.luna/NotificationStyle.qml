pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell
import qs.Commons
import qs.Ui
import "../k1/qml/Tokens.js" as K1

// Move the native deck as one unit so its input region, hover geometry,
// keyboard selection and action buttons travel with it.
Item {
    id: skin
    required property var service
    required property var strings
    required property var barWindow
    required property int cableHeight
    property var outputs: null
    onServiceChanged: outputs = service?.data.find(child => child instanceof Variants) ?? null
    readonly property var surface: outputs?.instances.find(window =>
        window.screen === barWindow?.screen && "showingNotifications" in window) ?? null
    // The tail is a sibling of the clipper. Locate it only on display changes.
    property var clipper: null
    onSurfaceChanged: clipper = surface?.contentItem.children.find(item => "motionInset" in item) ?? null
    readonly property var deck: clipper?.children.find(item => item instanceof Item && item !== viewport) ?? null
    readonly property int tailHeight: Style.space(20)
    readonly property int clearance: (barWindow?.height ?? 0) + Style.space(4)
        + (cableHeight ? cableHeight + Style.space(K1.gap) : tailHeight)
    readonly property int availableHeight: Math.max(0, (surface?.height ?? 0) - clearance - Style.space(4))
    readonly property int overflow: Math.max(0, Math.ceil((deck?.height ?? 0) - availableHeight))
    readonly property bool scrolling: !!surface?.showingNotifications && overflow > 0
    readonly property var selection: service?.keyboardMode ? service.placements[service.keyboardKey] : null
    property int offset: 0
    onScrollingChanged: if (!scrolling) offset = 0
    onOverflowChanged: reveal()
    onSelectionChanged: reveal()

    function reveal() {
        let top = offset
        if (selection) {
            const bottom = selection.y + selection.height
            top = Math.min(selection.y, Math.max(top, bottom - availableHeight))
        }
        offset = Math.max(0, Math.min(overflow, top))
    }

    // Omarchy normally skips cards below the screen. Once the stack
    // scrolls, the next card can always be brought into the viewport.
    function stepSelection(step) {
        const order = service.keyboardOrder()
        const index = order.indexOf(service.keyboardKey)
        if (index >= 0 && order[index + step]) service.startKeyboard(order[index + step])
    }

    function dismissSelection() {
        const order = service.keyboardOrder()
        const index = order.indexOf(service.keyboardKey)
        if (index < 0) return
        const adjacent = order[index + 1] ?? order[index - 1]
        service.keyboardPressed(Qt.Key_Delete, "")
        if (adjacent && service.keyboardMode && service.keyboardKey !== adjacent)
            service.startKeyboard(adjacent)
    }

    function find(item, match) {
        if (!item || match(item)) return item
        for (const child of item.children) {
            const found = find(child, match)
            if (found) return found
        }
        return null
    }

    Binding {
        target: skin.clipper
        property: "anchors.topMargin"
        when: !!skin.deck
        value: Math.max(Style.space(4), Math.round((skin.surface?.height ?? 0) - (skin.deck?.height ?? 0) - skin.clearance))
    }
    Binding {
        target: skin.deck
        property: "anchors.rightMargin"
        value: Math.min(Style.space(8), (skin.clipper?.width ?? 0) - (skin.deck?.width ?? 0))
    }

    // Keep both the painted stack and the Wayland input region above the
    // taskbar. Scroll the original cards so their actions move with them.
    Binding { target: skin.clipper; property: "height"; when: skin.scrolling; value: skin.availableHeight }
    Binding { target: skin.deck; property: "y"; when: skin.scrolling; value: -skin.offset }
    Binding {
        target: skin.surface?.mask ?? null
        property: "item"
        when: skin.scrolling
        value: viewport
    }
    Item {
        id: viewport
        parent: skin.clipper
        x: skin.deck?.x ?? 0
        width: skin.deck?.width ?? 0
        height: skin.availableHeight
        z: 1
        visible: skin.scrolling
        Accessible.role: Accessible.ScrollBar
        Accessible.name: skin.strings.t("touchpad.scroll")
        Accessible.onIncreaseAction: if (visible) skin.offset = Math.min(skin.overflow, skin.offset + Style.space(60))
        Accessible.onDecreaseAction: if (visible) skin.offset = Math.max(0, skin.offset - Style.space(60))
        Shortcut {
            sequences: ["Up", "K", "Shift+Tab"]
            enabled: skin.scrolling && !!skin.surface?.takesKeyboard
            onActivated: skin.stepSelection(-1)
        }
        Shortcut {
            sequences: ["Down", "J", "Tab"]
            enabled: skin.scrolling && !!skin.surface?.takesKeyboard
            onActivated: skin.stepSelection(1)
        }
        Shortcut {
            sequences: ["Delete", "Backspace"]
            enabled: skin.scrolling && !!skin.surface?.takesKeyboard
            onActivated: skin.dismissSelection()
        }
        MouseArea {
            id: scrollArea
            anchors.fill: parent
            acceptedButtons: Qt.NoButton
            LunaScrollInput { viewport: scrollArea }
            onWheel: event => {
                const delta = event.phase === Qt.ScrollUpdate || (Math.abs(event.angleDelta.y) < 120 && event.pixelDelta.y)
                    ? event.pixelDelta.y : event.angleDelta.y * Style.space(60) / 120
                skin.offset = Math.max(0, Math.min(skin.overflow, skin.offset - delta))
                event.accepted = true
            }
        }
    }
    Rectangle {
        parent: skin.surface?.contentItem ?? null
        visible: skin.scrolling
        x: (skin.clipper?.x ?? 0) + viewport.x - width - Style.space(K1.tight)
        width: Style.space(4)
        radius: width / 2
        height: Math.min(viewport.height, Math.max(Style.space(15),
            viewport.height * viewport.height / Math.max(1, viewport.height + skin.overflow)))
        y: (skin.clipper?.y ?? 0) + (viewport.height - height) * skin.offset / Math.max(1, skin.overflow)
        color: K1.blue
        border.color: K1.active
    }

    Instantiator {
        model: ScriptModel {
            readonly property var cards: skin.deck?.children.filter(item => "place" in item && "sole" in item) ?? []
            function sync() { values = cards }
            onCardsChanged: Qt.callLater(sync)
        }
        delegate: QtObject {
            id: toast
            required property var modelData
            readonly property var face: modelData?.children.find(item => item instanceof BorderSurface) ?? null
            property var close: null
            property var heading: null
            property var body: null
            property Item activation: Item {
                parent: toast.modelData
                anchors.fill: parent
                visible: !!skin.surface?.showingNotifications && !toast.modelData?.place?.hidden
                Accessible.role: Accessible.Button
                Accessible.name: toast.heading?.text || toast.body?.text || ""
                Accessible.description: toast.heading?.text ? toast.body?.text ?? "" : ""
                Accessible.selected: !!toast.modelData?.selected
                Accessible.onPressAction: if (visible && enabled && !toast.modelData.redacted) toast.modelData.activated()
            }
            property Instantiator actions: Instantiator {
                readonly property var area: skin.find(toast.modelData, item => "segmentHeight" in item && "shown" in item)
                readonly property var row: area?.children.find(child => child.children.some(item => "deed" in item))
                model: row?.children.filter(item => "deed" in item) ?? []
                delegate: Item {
                    required property var modelData
                    parent: modelData
                    anchors.fill: parent
                    visible: toast.activation.visible && !toast.modelData.redacted && !!toast.actions.area?.shown
                    Accessible.role: Accessible.Button
                    Accessible.name: visible ? modelData.deed.label : ""
                    Accessible.ignored: !visible
                    Accessible.onPressAction: if (visible && enabled) toast.modelData.doDeed(modelData.deed)
                }
            }
            Component.onCompleted: {
                heading = skin.find(modelData, item => item instanceof Text && item.font.bold && item.elide === Text.ElideRight)
                body = skin.find(modelData, item => item instanceof Text && "restHeight" in item)
                const cross = skin.find(modelData, item => item instanceof Text && item.text === "✕" && "hot" in item.parent)
                close = cross?.parent ?? null
            }
            property Binding rounding: Binding { target: toast.face; property: "radius"; value: Style.space(K1.radius) }
            property Binding titleFont: Binding { target: toast.heading; property: "font.family"; value: Style.font.family }
            property Binding bodyFont: Binding { target: toast.body; property: "font.family"; value: Style.font.family }
            property Binding bodySize: Binding { target: toast.body; property: "font.pixelSize"; value: Style.font.body }
            property Binding showClose: Binding {
                target: toast.close
                property: "opacity"
                when: !!toast.close && !!toast.modelData?.rightSideReserved && !toast.modelData?.ageText
                value: 1
            }
            property BalloonClose button: BalloonClose {
                parent: toast.close
                Accessible.role: Accessible.Button
                Accessible.name: skin.strings.t("close")
                Accessible.description: toast.activation.Accessible.name
                Accessible.ignored: !toast.activation.visible || !toast.close?.opacity
                Accessible.onPressAction: if (enabled && visible && !Accessible.ignored) toast.modelData.dismissed()
                anchors.centerIn: parent
                hot: !!toast.close?.hot
                down: !!toast.close?.children.find(child => child instanceof MouseArea)?.pressed && hot
                z: 1
            }
            property Rectangle shade: Rectangle {
                parent: toast.modelData
                z: -1
                x: 2
                y: 2
                radius: toast.face?.radius ?? 0
                width: toast.face?.width ?? 0
                height: toast.face?.height ?? 0
                color: Qt.alpha(K1.black, 0.22)
            }
            property BalloonTail tail: BalloonTail {
                // The surface mask still covers just the original notification.
                parent: skin.surface?.contentItem ?? null
                visible: !skin.scrolling && !skin.cableHeight && !!skin.clipper?.visible && !!toast.face && !!toast.modelData?.sole
                    && toast.modelData.enabled && toast.modelData.opacity > 0 && !toast.modelData.selected
                opacity: toast.modelData?.opacity ?? 0
                z: 1
                width: Style.space(24)
                height: skin.tailHeight
                x: (skin.clipper?.x ?? 0) + (skin.deck?.x ?? 0) + (skin.deck?.width ?? 0) - Style.space(68)
                y: (skin.clipper?.y ?? 0) + (skin.deck?.height ?? 0) - 1
                fill: Color.notifications.background
                outline: Color.notifications.border
            }
        }
    }
}
