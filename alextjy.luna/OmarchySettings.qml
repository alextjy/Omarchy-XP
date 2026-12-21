pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons

SettingsSection {
    id: panel
    required property var host
    visible: host.page === "omarchySettings"
    title: host.strings.t("omarchySettings")
    dense: true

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
        topPadding: Style.space(5)
        bottomPadding: Style.space(2)
        textFormat: Text.PlainText
        text: panel.host.strings.t("omarchy." + heading)
        wrapMode: Text.Wrap
        color: "#0046d5"
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        font.bold: true
    }

    component Options: Column {
        id: options
        required property string heading
        required property var keys
        width: parent.width
        spacing: Style.space(5)
        Heading { heading: options.heading }
        Repeater {
            model: panel.visible ? options.keys : []
            delegate: Flow {
                id: row
                required property string modelData
                readonly property var option: control.snapshot?.[modelData]
                readonly property bool stacked: width < Style.space(345)
                width: options.width
                spacing: Style.space(4)
                Text {
                    id: caption
                    Accessible.ignored: true
                    width: row.stacked ? parent.width : parent.width - picker.width - parent.spacing
                    height: row.stacked ? implicitHeight : Math.max(implicitHeight, picker.height)
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    color: row.option ? "black" : "#77776d"
                    text: panel.host.strings.t("omarchy." + row.modelData)
                }
                InputPicker {
                    id: picker
                    width: row.stacked ? parent.width : Math.round(parent.width * 0.53)
                    enabled: !!row.option && control.ready && !(panel.host.modified && row.modelData === "barPosition")
                    Accessible.name: caption.text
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
        spacing: Style.space(8)
        OmarchyControl {
            id: control
            host: panel.host
            page: "settings"
            hint: host.strings.t(host.modified ? "omarchy.settingsDrafts" : "omarchy.settingsHint")
            onCompleted: action => {
                // Release the overlay's exclusive keyboard grab for the native menu.
                if (action === "menu") panel.host.dismiss()
            }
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
            spacing: Style.space(6)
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
