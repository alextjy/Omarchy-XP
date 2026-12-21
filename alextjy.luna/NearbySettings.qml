pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Io
import qs.Commons
import "lock" as Lock
import "lock/Nearby.js" as Nearby

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var options: host.nearby
    readonly property bool paired: !!options.fingerprint
    readonly property bool lidMode: options.mode === "lid"
    property bool laptop: false
    readonly property bool preview: pairing.running || (paired && options.mode === "off")
    property string candidate: ""
    property var sample: Nearby.initial()
    property var report: ({})
    readonly property int rssi: Number.isInteger(report.rssi) ? report.rssi : 0
    spacing: Style.space(12)

    function save(changes) {
        const next = Object.assign({}, host.values.nearby, changes)
        return host.update({nearby: next})
    }

    function refresh() {
        if (preview) {
            report = {rssi: Nearby.fresh(sample, Date.now()) ? sample.level : null, failed: !!reader.item?.failed}
            return
        }
        const result = IpcRegistry.call("lock", "nearbyStatus", [])
        try { report = result.ran ? JSON.parse(result.output) : {failed: true} }
        catch (_) { report = {failed: true} }
    }

    function observe(fingerprint, rssi, at) {
        if (paired && fingerprint !== options.fingerprint) return
        if (candidate && candidate !== fingerprint && Nearby.fresh(sample, at)) return
        if (candidate !== fingerprint) sample = Nearby.initial()
        candidate = fingerprint
        sample = Nearby.observe(sample, rssi, at, options)
        refresh()
    }

    function clear() {
        candidate = ""
        sample = Nearby.initial()
        report = {}
    }

    onPreviewChanged: clear()
    Process {
        running: true
        command: ["omarchy-hw-laptop"]
        onExited: code => panel.laptop = code === 0
    }
    Timer {
        id: pairing
        interval: 120000
    }
    Loader {
        id: reader
        active: panel.preview
        sourceComponent: Lock.NearbyRadio {
            identity: panel.options.fingerprint
            program: Qt.resolvedUrl("../alextjy.luna-lock/luna-nearby")
            onReading: (fingerprint, rssi, at) => panel.observe(fingerprint, rssi, at)
            onReset: panel.clear()
        }
    }
    Timer {
        interval: 1000
        running: panel.visible && (panel.paired || panel.preview)
        triggeredOnStart: true
        repeat: true
        onTriggered: panel.refresh()
    }

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: "#384964"
    }

    SettingsSection {
        title: panel.strings.t("nearbyTab")
        art: "lock"
        contentItem: Column {
            spacing: Style.space(8)
            Label {
                visible: !panel.paired
                text: panel.strings.t("nearby.setup")
            }
            Label {
                visible: !panel.paired && panel.laptop
                text: panel.strings.t("nearby.lid")
            }
            Label {
                visible: panel.paired || pairing.running
                color: panel.report.failed ? "#993300" : "#164b94"
                font.bold: true
                text: panel.report.failed ? panel.strings.t("nearby.error")
                    : !panel.rssi ? panel.strings.t("nearby.wait")
                    : panel.strings.t("nearby.signal").arg(Nearby.display(panel.options.fingerprint || panel.candidate))
                        .arg(I18n.formatNumber(panel.rssi))
            }
            Label {
                visible: !panel.lidMode && panel.options.mode !== "off" && !!panel.rssi && !panel.report.failed
                text: panel.strings.t(panel.report.armed ? "nearby.armed" : "nearby.arming")
            }
            Label {
                visible: panel.lidMode && !!panel.report.lidFailed
                color: "#993300"
                text: panel.strings.t("nearby.lidError")
            }
            Flow {
                width: parent.width
                spacing: Style.space(6)
                LunaButton {
                    visible: !panel.paired
                    width: Math.min(implicitWidth, parent.width)
                    primary: true
                    enabled: !pairing.running || (!!panel.rssi && !!panel.candidate)
                    text: panel.strings.t(pairing.running ? "nearby.trust" : "nearby.pair")
                    onClicked: {
                        if (!pairing.running) {
                            pairing.start()
                            return
                        }
                        if (!panel.candidate || !Nearby.fresh(panel.sample, Date.now()) || panel.sample.level === null) return
                        if (panel.save({fingerprint: panel.candidate, near: Nearby.calibration(panel.sample.level),
                                        mode: panel.laptop ? "lid" : "off"}))
                            pairing.stop()
                    }
                }
                LunaButton {
                    visible: pairing.running
                    text: panel.strings.t("cancel")
                    onClicked: pairing.stop()
                }
                LunaButton {
                    visible: panel.paired
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("nearby.forget")
                    onClicked: if (panel.host.update({nearby: undefined})) panel.clear()
                }
            }
        }
    }

    SettingsSection {
        visible: panel.paired
        title: panel.strings.t("nearby.mode")
        contentItem: Column {
            spacing: Style.space(6)
            Repeater {
                model: Nearby.modes
                delegate: LunaCheck {
                    required property string modelData
                    width: parent.width
                    Accessible.role: Accessible.RadioButton
                    wrapLabel: true
                    text: panel.strings.t("nearby." + modelData)
                    checked: panel.options.mode === modelData
                    onPicked: if (!checked) panel.save({mode: modelData})
                }
            }
            Label {
                text: panel.lidMode ? panel.strings.t("nearby.lidHint").arg(I18n.formatNumber(Nearby.lidWindowMs / 1000))
                    : panel.strings.t("nearby.hint")
            }
        }
    }

    SettingsSection {
        visible: panel.paired
        title: panel.strings.t("nearby.calibrate")
        contentItem: Column {
            spacing: Style.space(8)
            Label {
                text: panel.lidMode ? panel.strings.t("nearby.lidLimit").arg(I18n.formatNumber(panel.options.near))
                    : panel.strings.t("nearby.limits").arg(I18n.formatNumber(panel.options.near))
                        .arg(I18n.formatNumber(panel.options.far))
            }
            Flow {
                width: parent.width
                spacing: Style.space(6)
                LunaButton {
                    width: Math.min(implicitWidth, parent.width)
                    enabled: !!panel.rssi
                    text: panel.strings.t("nearby.here")
                    onClicked: panel.save({near: Nearby.calibration(panel.rssi)})
                }
                LunaButton {
                    enabled: panel.options.near > -85
                    text: "−3 dB"
                    onClicked: panel.save({near: Math.max(-85, panel.options.near - 3)})
                }
                LunaButton {
                    enabled: panel.options.near < -35
                    text: "+3 dB"
                    onClicked: panel.save({near: Math.min(-35, panel.options.near + 3)})
                }
            }
        }
    }
}
