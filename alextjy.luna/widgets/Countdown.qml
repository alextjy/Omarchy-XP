pragma ComponentBehavior: Bound
import QtQuick
import "../../k1/qml/Tokens.js" as K1

Column {
    id: timer
    required property var api
    readonly property real deadline: api.options.deadline ?? 0
    readonly property int duration: (api.options.minutes ?? 25) * 60
    readonly property int remaining: deadline ? Math.max(0, Math.ceil((deadline - api.now.getTime()) / 1000))
        : api.options.remaining ?? duration
    readonly property bool running: deadline > 0 && remaining > 0

    function digits(n) { return String(n).padStart(2, "0") }

    WidgetText {
        api: timer.api
        width: parent.width
        height: parent.height * .22
        text: timer.remaining ? api.options.label || api.t("countdown") : api.t("finished")
    }
    WidgetText {
        api: timer.api
        width: parent.width
        height: parent.height * .46
        fontSizeMode: Text.Fit
        font.pixelSize: height
        font.family: api.monoFamily
        font.bold: true
        color: timer.remaining ? api.ink : K1.danger
        text: (timer.remaining >= 3600 ? timer.digits(Math.floor(timer.remaining / 3600)) + ":" : "")
            + timer.digits(Math.floor(timer.remaining / 60) % 60) + ":" + timer.digits(timer.remaining % 60)
    }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: timer.api.dp(K1.gap)
        WidgetButton {
            api: timer.api
            width: timer.width * .42
            text: api.t(timer.running ? "pause" : "start")
            onClicked: {
                if (timer.running) api.save({deadline: 0, remaining: timer.remaining})
                else api.save({deadline: Date.now() + 1000 * (timer.remaining || timer.duration)})
            }
        }
        WidgetButton {
            api: timer.api
            width: timer.width * .42
            text: api.t("reset")
            onClicked: api.save({deadline: 0, remaining: timer.duration})
        }
    }
}
