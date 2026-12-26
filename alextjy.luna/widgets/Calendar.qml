pragma ComponentBehavior: Bound
import QtQuick
import "../../k1/qml/Tokens.js" as K1

Column {
    id: calendar
    required property var api
    readonly property date today: api.now
    property int offset: 0
    property int selected: 0
    readonly property date first: new Date(today.getFullYear(), today.getMonth() + offset, 1)
    readonly property int start: (first.getDay() + 7 - api.locale.firstDayOfWeek) % 7
    readonly property int last: new Date(first.getFullYear(), first.getMonth() + 1, 0).getDate()
    readonly property int day: selected || (offset ? 1 : today.getDate())
    readonly property string month: Qt.formatDate(first, "yyyy-MM")
    readonly property var lunar: api.payload.month === month ? api.payload.days?.[day - 1] : null
    onMonthChanged: {
        selected = 0
        api.action("month:" + month)
    }

    function holiday(d) {
        const date = month + "-" + String(d).padStart(2, "0")
        const custom = api.options.holidays?.[date]
        if (custom) return String(custom)
        const fixed = {"01-01": "newYear", "12-25": "christmas"}
        const label = fixed[date.slice(5)]
        if (label) return api.t(label)
        const info = api.payload.month === month ? api.payload.days?.[d - 1] : null
        if (!info || info[2]) return ""
        const lunarLabel = ({"1-1": "spring", "1-15": "lantern", "5-5": "dragon", "8-15": "moon"})[info[0] + "-" + info[1]]
        return lunarLabel ? api.t(lunarLabel) : ""
    }

    Item {
        width: parent.width
        height: calendar.api.dp(28)
        WidgetButton {
            api: calendar.api
            text: "‹"
            Accessible.name: api.t("previousMonth")
            width: height
            onClicked: --calendar.offset
        }
        WidgetText {
            api: calendar.api
            anchors.centerIn: parent
            width: parent.width - api.dp(64)
            text: calendar.first.toLocaleDateString(api.locale, api.language.startsWith("zh") ? "yyyy年M月" : "MMMM yyyy")
            font.bold: true
            pixels: K1.title
            TapHandler { onTapped: { calendar.offset = 0; calendar.selected = 0 } }
        }
        WidgetButton {
            api: calendar.api
            anchors.right: parent.right
            text: "›"
            Accessible.name: api.t("nextMonth")
            width: height
            onClicked: ++calendar.offset
        }
    }
    Grid {
        id: days
        columns: 7
        width: parent.width
        height: calendar.height - calendar.api.dp(54)
        Repeater {
            model: 49
            delegate: Rectangle {
                id: cell
                required property int index
                readonly property int d: index - 6 - calendar.start
                readonly property bool valid: index >= 7 && d >= 1 && d <= calendar.last
                readonly property bool current: valid && calendar.day === d
                width: days.width / 7
                height: days.height / 7
                radius: 3
                color: current ? K1.blue : "transparent"
                border.width: valid && !calendar.offset && d === calendar.today.getDate() ? 1 : 0
                border.color: K1.hot
                WidgetText {
                    api: calendar.api
                    anchors.fill: parent
                    pixels: cell.index < 7 ? K1.fine : K1.small
                    text: cell.index < 7 ? api.locale.dayName((cell.index + api.locale.firstDayOfWeek) % 7, Locale.ShortFormat)
                        : cell.valid ? String(cell.d) : ""
                    color: cell.current ? K1.paper : cell.valid && calendar.holiday(cell.d) ? K1.danger
                        : cell.index < 7 ? api.accent : api.ink
                    font.bold: cell.current
                }
                TapHandler { enabled: cell.valid; onTapped: calendar.selected = cell.d }
            }
        }
    }
    WidgetText {
        api: calendar.api
        width: parent.width
        height: api.dp(24)
        color: api.accent
        text: {
            const lunar = calendar.lunar
            const parts = [calendar.holiday(calendar.day)]
            if (lunar && api.options.lunar !== false)
                parts.push(api.t(lunar[2] ? "leapDate" : "lunarDate").arg(lunar[0]).arg(lunar[1]))
            return parts.filter(Boolean).join("   ·   ") || calendar.month + "-" + String(calendar.day).padStart(2, "0")
        }
    }
}
