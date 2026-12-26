pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "TouchpadOptions.js" as TouchpadOptions

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var pad: host.touchpad
    width: parent.width
    spacing: Style.space(K1.gap)

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: enabled ? K1.text : K1.disabled
        wrapMode: Text.Wrap
    }

    component Check: SettingsCheck {
        required property string option
        text: panel.strings.t("touchpad." + option)
        checked: panel.pad[option]
        onPicked: next => panel.host.setTouchpad(option, next)
    }

    component Field: SettingsField {
        required property string option
        caption: panel.strings.t("touchpad." + option)
    }

    component Mode: Field {
        id: mode
        required property string first
        required property string second
        InputPicker {
            x: mode.fieldX
            y: mode.fieldY
            width: mode.fieldWidth
            rowHeight: Style.space(K1.buttonHeight)
            foreground: enabled ? K1.text : K1.disabled
            background: K1.paper
            accent: K1.blue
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
        SettingsSlider {
            id: slider
            x: range.fieldX
            y: range.fieldY
            width: Math.max(0, range.fieldWidth - amount.width)
            height: Style.space(K1.buttonHeight)
            pageStep: 10
            Accessible.name: range.caption
            Accessible.description: amount.text
            minimum: TouchpadOptions.ranges[range.option][0]
            maximum: TouchpadOptions.ranges[range.option][1]
            current: panel.pad[range.option]
            onReleased: next => {
                if (value !== next) panel.host.setTouchpad(range.option, next)
                liveValue = value
            }
        }
        Label {
            id: amount
            Accessible.ignored: true
            anchors.right: parent.right
            anchors.rightMargin: range.inset
            anchors.verticalCenter: slider.verticalCenter
            font.family: K1.mono
            font.pixelSize: Style.space(K1.small)
            width: Math.max(Style.space(52), implicitWidth + Style.space(K1.gap))
            horizontalAlignment: Text.AlignRight
            text: I18n.formatNumber(slider.liveValue) + "%"
        }
    }

    Label {
        color: K1.muted
        visible: text.length > 0
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
        text: {
            if (panel.pad.devices < 0) return panel.strings.t("touchpad.unavailable")
            if (!panel.pad.devices) return panel.strings.t("touchpad.disconnected")
            if (panel.pad.speedFailed) return panel.strings.t("touchpad.speedFailed")
            return ""
        }
    }
    SettingsSection {
        title: panel.strings.t("touchpad.point")
        contentItem: Column {
            Speed { option: "sensitivity"; enabled: panel.pad.devices >= 0 }
            Check { option: "tap_to_click" }
            Check { option: "clickfinger_behavior" }
            Check { option: "disable_while_typing" }
        }
    }
    SettingsSection {
        title: panel.strings.t("touchpad.drag")
        contentItem: Column {
            Mode {
                option: "drag_3fg"
                enabled: panel.pad.dragSupported
                first: panel.strings.t("touchpad.three")
                second: panel.strings.t("touchpad.four")
            }
            Label {
                bottomPadding: Style.space(K1.tight)
                color: K1.muted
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
