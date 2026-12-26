pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "lock/Nearby.js" as Nearby

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var options: host.nearby
    readonly property bool paired: !!options.fingerprint
    readonly property bool lidMode: options.mode === "lid"
    readonly property var control: host.nearbyControl
    readonly property bool pairing: control.pairing
    property var report: ({})
    readonly property int rssi: Number.isInteger(report.rssi) ? report.rssi : 0
    spacing: Style.space(K1.inset)

    Component.onCompleted: control.panels++
    Component.onDestruction: if (control) control.panels--

    function act(action, args = {}) {
        const result = control.run(action, args, true)
        report = result.error ? control.run("status") : result
    }

    Timer {
        interval: 1000
        running: panel.visible && (panel.paired || panel.pairing)
        triggeredOnStart: true
        repeat: true
        onTriggered: panel.act("status")
    }

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: K1.muted
    }

    SettingsSection {
        id: remote
        readonly property var control: panel.host.remoteControl
        readonly property var status: control.status
        title: panel.strings.t("remote.title")
        contentItem: Column {
            spacing: Style.space(K1.gap)
            Label {
                color: remote.status.state === "failed" ? K1.danger : K1.muted
                text: panel.strings.t("remote." + remote.status.state)
            }
            Label {
                visible: !!(remote.status.code || remote.status.peer)
                font.family: remote.status.code ? K1.mono : Style.font.family
                text: remote.status.code ? remote.status.address + "     " + remote.status.code : remote.status.peer || ""
                font.bold: true
                color: K1.activeText
            }
            LunaButton {
                width: Math.min(implicitWidth, parent.width)
                text: panel.strings.t(remote.control.active ? "remote.stop" : "remote.start")
                onClicked: remote.control.active ? remote.control.run("stop") : remote.control.run("start", {confirm: true})
            }
        }
    }

    SettingsSection {
        title: panel.strings.t("nearby.title")
        contentItem: Column {
            spacing: Style.space(K1.gap)
            Label {
                visible: !panel.paired
                text: panel.strings.t("nearby.setup")
            }
            Label {
                visible: !panel.paired && panel.control.laptop
                text: panel.strings.t("nearby.lid")
            }
            Label {
                visible: panel.paired || panel.pairing
                color: panel.report.failed ? K1.danger : K1.activeText
                font.bold: true
                text: panel.report.failed ? panel.strings.t("nearby.error")
                    : !panel.rssi ? panel.strings.t("nearby.wait")
                    : panel.strings.t("nearby.signal").arg(panel.report.display)
                        .arg(I18n.formatNumber(panel.rssi))
            }
            Label {
                visible: !panel.lidMode && panel.options.mode !== "off" && !!panel.rssi && !panel.report.failed
                text: panel.strings.t(panel.report.armed ? "nearby.armed" : "nearby.arming")
            }
            Label {
                visible: panel.lidMode && !!panel.report.lidFailed
                color: K1.danger
                text: panel.strings.t("nearby.lidError")
            }
            Flow {
                width: parent.width
                spacing: Style.space(K1.gap)
                LunaButton {
                    visible: !panel.paired
                    width: Math.min(implicitWidth, parent.width)
                    primary: true
                    enabled: !panel.pairing || (!!panel.rssi && !!panel.report.candidate)
                    text: panel.strings.t(panel.pairing ? "nearby.trust" : "nearby.pair")
                    onClicked: panel.pairing
                        ? panel.act("trust", {fingerprint: panel.report.candidate, confirm: true})
                        : panel.act("pair")
                }
                LunaButton {
                    visible: panel.pairing
                    text: panel.strings.t("cancel")
                    onClicked: panel.act("cancel")
                }
                LunaButton {
                    visible: panel.paired
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("nearby.forget")
                    onClicked: panel.act("forget", {confirm: true})
                }
            }
        }
    }

    SettingsSection {
        visible: panel.paired
        title: panel.strings.t("nearby.mode")
        contentItem: Column {
            Repeater {
                model: Nearby.modes
                delegate: SettingsCheck {
                    required property string modelData
                    width: parent.width
                    Accessible.role: Accessible.RadioButton
                    text: panel.strings.t("nearby." + modelData)
                    checked: panel.options.mode === modelData
                    onPicked: if (!checked) panel.act("mode", {mode: modelData, confirm: true})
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
            spacing: Style.space(K1.gap)
            Label {
                text: panel.lidMode ? panel.strings.t("nearby.lidLimit").arg(I18n.formatNumber(panel.options.near))
                    : panel.strings.t("nearby.limits").arg(I18n.formatNumber(panel.options.near))
                        .arg(I18n.formatNumber(panel.options.far))
            }
            Flow {
                width: parent.width
                spacing: Style.space(K1.gap)
                LunaButton {
                    width: Math.min(implicitWidth, parent.width)
                    enabled: !!panel.rssi
                    text: panel.strings.t("nearby.here")
                    onClicked: panel.act("calibrate")
                }
                LunaButton {
                    enabled: panel.options.near > -85
                    text: "−3 dB"
                    onClicked: panel.act("adjust", {delta: -3})
                }
                LunaButton {
                    enabled: panel.options.near < -35
                    text: "+3 dB"
                    onClicked: panel.act("adjust", {delta: 3})
                }
            }
        }
    }
}
