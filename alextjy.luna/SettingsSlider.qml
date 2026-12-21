import QtQuick
import qs.Ui as Ui

Ui.PanelSlider {
    id: slider
    // Qt Quick reads these property names for the AT-SPI Value interface.
    readonly property real minimumValue: minimum
    readonly property real maximumValue: maximum
    readonly property real stepSize: step
    required property real current
    value: current
    // A direct AT-SPI value write must follow the same validation and save
    // path as a keyboard step. Restore the accepted value on rejection.
    onValueChanged: {
        if (value === current) return
        const requested = value
        value = Qt.binding(() => slider.current)
        if (Number.isFinite(requested)) adjust(Math.round(requested))
    }
    property int pageStep: Math.max(1, Math.round((maximum - minimum) / 10))
    activeFocusOnTab: true
    step: 1
    integer: true
    onDraggingChanged: if (dragging) forceActiveFocus(Qt.MouseFocusReason)
    Accessible.role: Accessible.Slider
    Accessible.focusable: true
    Accessible.onIncreaseAction: adjust(value + step)
    Accessible.onDecreaseAction: adjust(value - step)

    function adjust(next) {
        if (!visible || !enabled || dragging) return
        next = Math.max(minimum, Math.min(maximum, next))
        if (next !== current) released(next)
    }

    Keys.onPressed: event => {
        if (dragging || event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
        switch (event.key) {
        case Qt.Key_Left: case Qt.Key_Down: adjust(value - step); break
        case Qt.Key_Right: case Qt.Key_Up: adjust(value + step); break
        case Qt.Key_PageUp: adjust(value + pageStep); break
        case Qt.Key_PageDown: adjust(value - pageStep); break
        case Qt.Key_Home: adjust(minimum); break
        case Qt.Key_End: adjust(maximum); break
        default: return
        }
        event.accepted = true
    }
    LunaFocus { anchors.fill: parent; visible: slider.activeFocus }
    SelectorStyle { control: slider }
}
