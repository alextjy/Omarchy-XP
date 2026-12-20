pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import qs.Ui as Ui
import "TouchpadOptions.js" as TouchpadOptions

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var pad: host.touchpad
    width: parent.width
    spacing: Style.space(8)

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: enabled ? "black" : "#77776d"
        wrapMode: Text.Wrap
    }

    component Check: LunaCheck {
        id: check
        required property string option
        width: parent.width
        implicitHeight: Math.max(Style.space(24), contentItem.implicitHeight + Style.space(6))
        Binding { target: check.contentItem; property: "wrapMode"; value: Text.Wrap }
        Binding { target: check.contentItem; property: "elide"; value: Text.ElideNone }
        text: panel.strings.t("touchpad." + option)
        checked: panel.pad[option]
        onPicked: next => panel.host.setTouchpad(option, next)
    }

    component Field: Item {
        id: row
        required property string option
        readonly property string caption: panel.strings.t("touchpad." + option)
        readonly property bool stacked: width < Style.space(335) || heading.implicitWidth + Style.space(6) > width * 0.45
        readonly property int fieldWidth: stacked ? width : Math.round(width * 0.55)
        width: parent.width
        height: Style.space(29) + (stacked ? heading.height : 0)
        Label {
            id: heading
            y: row.stacked ? 0 : Math.round((row.height - height) / 2)
            width: row.stacked ? parent.width : parent.width - row.fieldWidth - Style.space(6)
            text: row.caption
        }
    }

    component Mode: Field {
        id: mode
        required property string first
        required property string second
        InputPicker {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Style.space(3)
            width: mode.fieldWidth
            Accessible.name: mode.caption
            selection: String(panel.pad[mode.option])
            options: [
                {value: "0", label: panel.strings.t("disabled")},
                {value: "1", label: mode.first},
                {value: "2", label: mode.second}
            ]
            onChanged: next => {
                if (!panel.host.setTouchpad(mode.option, Number(next))) value = selection
            }
        }
    }

    component Speed: Field {
        id: range
        Ui.PanelSlider {
            id: slider
            anchors.right: amount.left
            anchors.bottom: parent.bottom
            width: Math.max(0, range.fieldWidth - amount.width)
            height: Style.space(28)
            activeFocusOnTab: true
            Accessible.role: Accessible.Slider
            Accessible.name: range.caption
            Accessible.description: amount.text
            minimum: TouchpadOptions.ranges[range.option][0]
            maximum: TouchpadOptions.ranges[range.option][1]
            value: panel.pad[range.option]
            integer: true
            step: 1
            onDraggingChanged: if (dragging) forceActiveFocus(Qt.MouseFocusReason)
            onReleased: next => {
                if (value !== next) panel.host.setTouchpad(range.option, next)
                liveValue = value
            }
            Keys.onPressed: event => {
                if (dragging || event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
                let next = value
                switch (event.key) {
                case Qt.Key_Left: case Qt.Key_Down: next -= step; break
                case Qt.Key_Right: case Qt.Key_Up: next += step; break
                case Qt.Key_PageUp: next += 10; break
                case Qt.Key_PageDown: next -= 10; break
                case Qt.Key_Home: next = minimum; break
                case Qt.Key_End: next = maximum; break
                default: return
                }
                event.accepted = true
                released(Math.max(minimum, Math.min(maximum, next)))
            }
            LunaFocus { anchors.fill: parent; visible: slider.activeFocus }
        }
        SelectorStyle { control: slider }
        Label {
            id: amount
            anchors.right: parent.right
            anchors.verticalCenter: slider.verticalCenter
            width: Math.max(Style.space(52), implicitWidth + Style.space(6))
            horizontalAlignment: Text.AlignRight
            text: I18n.formatNumber(slider.liveValue) + "%"
        }
    }

    Label {
        visible: text.length > 0
        text: {
            if (panel.pad.devices < 0) return panel.strings.t("touchpad.unavailable")
            if (!panel.pad.devices) return panel.strings.t("touchpad.disconnected")
            if (panel.pad.speedFailed) return panel.strings.t("touchpad.speedFailed")
            return ""
        }
    }
    SettingsSection {
        title: panel.strings.t("touchpad.point")
        art: "pointer"
        dense: true
        contentItem: Column {
            Speed { option: "sensitivity"; enabled: panel.pad.devices >= 0 }
            Check { option: "tap_to_click" }
            Check { option: "clickfinger_behavior" }
            Check { option: "disable_while_typing" }
        }
    }
    SettingsSection {
        title: panel.strings.t("touchpad.drag")
        art: "trigger"
        dense: true
        contentItem: Column {
            Mode {
                option: "drag_3fg"
                enabled: panel.pad.dragSupported
                first: panel.strings.t("touchpad.three")
                second: panel.strings.t("touchpad.four")
            }
            Label {
                bottomPadding: Style.space(5)
                color: "#434343"
                text: {
                    const mode = panel.pad.drag_3fg
                    if (!panel.pad.dragSupported) return panel.strings.t("touchpad.dragUnavailable")
                    if (panel.pad.devices > 0 && panel.pad.fingers < (mode === 2 ? 4 : 3))
                        return panel.strings.t("touchpad.unsupported")
                    if (!mode) return panel.strings.t("touchpad.dragHint")
                    return panel.strings.t("touchpad.swipeHint").arg(panel.strings.t(mode === 1 ? "pad3" : "pad4"))
                }
            }
            Check { option: "tap_and_drag"; enabled: panel.pad.tap_to_click }
            Mode {
                option: "drag_lock"
                enabled: panel.pad.tap_to_click && panel.pad.tap_and_drag
                first: panel.strings.t("touchpad.timeout")
                second: panel.strings.t("touchpad.sticky")
            }
        }
    }
    SettingsSection {
        title: panel.strings.t("touchpad.scroll")
        art: "mouse"
        dense: true
        contentItem: Column {
            Speed { option: "scroll_factor" }
            Check { option: "natural_scroll" }
        }
    }
    LunaButton {
        width: Math.min(parent.width, implicitWidth)
        text: panel.strings.t("touchpad.reset")
        enabled: Object.keys(panel.pad.overrides).length > 0
        onClicked: panel.host.setTouchpad("reset", null)
    }
}
