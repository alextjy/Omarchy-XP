pragma ComponentBehavior: Bound
import QtQuick
import "../../k1/qml/Tokens.js" as K1

Item {
    id: weather
    required property var api
    readonly property var report: api.preview ? {place: api.options.city || "Taipei", temp: 22, low: 18,
        high: 26, humidity: 67, code: 2} : api.payload
    readonly property bool ready: Number.isFinite(report.temp)
    readonly property string condition: {
        const code = report.code
        if (code === 0) return "sunny"
        if (code <= 3) return "cloudy"
        if (code <= 48) return "fog"
        if (code >= 95) return "storm"
        if ((code >= 71 && code <= 77) || code >= 85) return "snow"
        return "rain"
    }

    function temperature(n) {
        if (!Number.isFinite(n)) return "—"
        return Math.round(api.options.fahrenheit ? n * 1.8 + 32 : n) + (api.options.fahrenheit ? " °F" : " °C")
    }

    Column {
        width: parent.width
        visible: weather.ready
        WidgetText {
            api: weather.api
            width: parent.width
            height: weather.height * .2
            text: [weather.report.place, weather.report.country].filter(Boolean).join(", ")
            font.bold: true
            pixels: K1.title
        }
        Row {
            width: parent.width
            height: weather.height * .37
            WidgetText {
                api: weather.api
                width: parent.width * .36
                height: parent.height
                text: ({"sunny":"☀","cloudy":"☁","fog":"≋","rain":"☂","storm":"ϟ","snow":"❄"})[weather.condition]
                color: weather.condition === "sunny" ? K1.hot : api.accent
                font.pixelSize: height * .95
            }
            WidgetText {
                api: weather.api
                width: parent.width * .64
                height: parent.height
                text: weather.temperature(weather.report.temp)
                font.bold: true
                font.pixelSize: height * .77
            }
        }
        WidgetText {
            api: weather.api
            width: parent.width
            height: weather.height * .22
            text: api.t(weather.condition) + "    " + weather.temperature(weather.report.low)
                + " – " + weather.temperature(weather.report.high)
        }
    }
    WidgetText {
        api: weather.api
        width: parent.width
        height: parent.height * .8
        visible: !weather.ready
        text: api.t(!api.options.city?.trim() ? "chooseCity" : weather.report.offline ? "offline"
            : weather.report.error ? "weatherError" : "loading")
        wrapMode: Text.Wrap
    }
    WidgetText {
        api: weather.api
        width: parent.width
        height: parent.height * .2
        anchors.bottom: parent.bottom
        text: (weather.report.stale ? api.t("stale") + " · " : "") + "Open-Meteo"
        pixels: K1.fine
        color: api.accent
    }
    TapHandler { onTapped: weather.api.action("settings") }
}
