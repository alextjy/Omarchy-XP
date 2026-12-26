pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

SettingsSection {
    id: panel
    required property var host
    visible: host.page === "omarchySettings"
    showHeading: false
    title: host.strings.t("omarchySettings")

    function optionLabel(key, value) {
        if (key === "textSize" && value !== "reset")
            return host.strings.t("omarchy.pixels").arg(value)
        if (key === "clock" || key === "verticalClock") {
            // Use the clock's locale and a fixed sample from ISO week 19.
            const sample = new Date(2026, 4, 4, 14, 30, 5)
            const format = value.replace(/\n/g, " ").replace("ww", I18n.formatNumber(19))
            return sample.toLocaleString(Qt.locale(I18n.formatLocale), format)
        }
        if (key === "icons") return value
        return host.strings.t("omarchy.value." + value, value)
    }

    component Heading: Text {
        required property string heading
        Accessible.role: Accessible.Heading
        Accessible.name: text
        width: parent.width
        topPadding: Style.space(K1.tight)
        bottomPadding: Style.space(K1.tight)
        textFormat: Text.PlainText
        text: panel.host.strings.t("omarchy." + heading)
        wrapMode: Text.Wrap
        color: K1.link
        font.family: Style.font.family
        font.pixelSize: Style.space(K1.small)
        font.weight: Font.DemiBold
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.line }
    }

    component Options: Column {
        id: options
        required property string heading
        required property var keys
        width: parent.width
        Heading { heading: options.heading }
        Repeater {
            model: panel.visible ? options.keys : []
            delegate: SettingsField {
                id: row
                required property string modelData
                readonly property var option: control.snapshot?.[modelData]
                width: options.width
                available: !!option
                caption: panel.host.strings.t("omarchy." + modelData)
                InputPicker {
                    x: row.fieldX
                    y: row.fieldY
                    width: row.fieldWidth
                    rowHeight: Style.space(K1.buttonHeight)
                    foreground: enabled ? K1.text : K1.disabled
                    background: K1.paper
                    accent: K1.blue
                    enabled: !!row.option && control.ready && !(panel.host.modified && row.modelData === "barPosition")
                    Accessible.name: row.caption
                    selection: row.option?.current ?? ""
                    options: row.option
                        ? row.option.choices.map(value => ({value, label: panel.optionLabel(row.modelData, value)}))
                        : [{value: "", label: control.busy && !control.snapshot
                            ? "…" : panel.host.strings.t("omarchy.unavailable")}]
                    onChanged: next => {
                        // Dropdown updates its value before emitting changed. The CLI
                        // owns the selection, including while a confirmation is open.
                        value = selection
                        if (!enabled || selection === next) return
                        const operation = {action: "set", key: row.modelData, before: selection, value: next}
                        Qt.callLater(control.request, operation, row.option.confirm, panel.optionLabel(row.modelData, next))
                    }
                    onEnabledChanged: if (!enabled && popupOpen) close()
                }
            }
        }
    }

    contentItem: Column {
        spacing: Style.space(K1.gap)
        OmarchyControl {
            id: control
            host: panel.host
            page: "settings"
            hint: host.strings.t(host.modified ? "omarchy.settingsDrafts" : "omarchy.settingsHint")
        }
        Options {
            heading: "windows"
            keys: ["workspace", "corners", "transparency", "gaps", "singleWindow",
                   "animations", "nightlight", "textSize", "icons"]
        }
        Options {
            heading: "panels"
            readonly property bool vertical: ["left", "right"].includes(control.snapshot?.barPosition?.current)
            keys: ["barPosition", "barBackground", vertical ? "verticalClock" : "clock",
                   "dockPosition", "dockVisibility", "dockBackground"]
        }
        Options {
            heading: "power"
            keys: ["dnd", "crash", "idle", "screensaver", "suspend", "profile", "charge"]
        }
        Options {
            heading: "apps"
            keys: ["browser", "editor", "terminal"]
        }
        Heading { heading: "more" }
        Flow {
            width: parent.width
            spacing: Style.space(K1.gap)
            Repeater {
                model: ["setup.region", "setup.keyboard", "setup.network", "setup.security", "setup.default",
                        "setup.config", "appearance.font", "appearance", "setup"]
                delegate: LunaButton {
                    required property string modelData
                    enabled: control.ready && !panel.host.modified
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.host.strings.t("omarchy.menu." + modelData)
                    onClicked: control.request({action: "menu", route: modelData})
                }
            }
        }
    }
}
