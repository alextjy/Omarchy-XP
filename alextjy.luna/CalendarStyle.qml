pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell
import qs.Commons
import "CalendarOptions.js" as Options
import "LunarCalendar.js" as Lunar
import "../k1/qml/Tokens.js" as K1

// Omarchy owns the locale, month navigation, week start and year meters.
// Follow its day delegates so the mark also moves when the date rolls over.
Item {
    id: skin
    required property var preferences
    required property bool active
    required property Item content
    required property int availableHeight
    readonly property bool compact: availableHeight > 0 && availableHeight < Style.space(310)
    property var calendar: ({grid: null, meters: [], heading: []})
    onContentChanged: {
        const result = {grid: null, meters: [], heading: []}
        if (content) collect(content, result)
        calendar = result
    }
    function collect(item, result) {
        if (item instanceof Row && item.modelData?.days) {
            result.grid = item.parent
            return
        }
        if (item instanceof Row && item.children.length === 2 && item.children.every(child => child instanceof Text)) {
            result.heading = Array.from(item.children)
            return
        }
        if (item instanceof Rectangle && item.children.length === 1 && item.children[0] instanceof Rectangle
            && item.parent.children.some(child => child instanceof Text && child.text.endsWith("%"))) {
            result.meters.push(item)
            return
        }
        for (const child of item.children) collect(child, result)
    }

    Instantiator {
        model: skin.calendar.heading
        delegate: Binding {
            required property var modelData
            required property int index
            target: modelData
            property: "font.pixelSize"
            value: Style.space((skin.compact ? 18 : 24) + 2 * index)
        }
    }

    readonly property var grid: calendar.grid
    Binding { target: skin.grid; property: "y"; when: skin.compact; value: Style.space(K1.inset) }
    Binding { target: skin.grid; property: "spacing"; when: skin.compact; value: Style.space(K1.tight) }
    Binding {
        target: skin.grid?.parent?.parent ?? null
        property: "spacing"
        when: skin.compact
        value: Style.space(K1.tight)
    }
    readonly property var header: grid?.children.find(item => item instanceof Row && !item.modelData?.days)
    readonly property var weeks: grid?.children.filter(item => item.modelData?.days) ?? []
    readonly property var cells: {
        const items = []
        for (const week of weeks)
            for (const cell of week.children)
                if (!(cell instanceof Repeater)) items.push(cell)
        return items
    }
    readonly property var days: cells.filter(item => item.modelData?.day)
    readonly property var options: preferences.calendar
    readonly property var strings: preferences.strings
    readonly property bool subscribed: !!options.countries.length || !!options.url
    readonly property string firstDay: days.length === 42 ? days[0].modelData.key : ""
    readonly property bool hasLunar: options.lunar && !!firstDay && days[14].modelData.year >= 1900
        && days[14].modelData.year <= 2100
    readonly property bool twoLines: hasLunar && rowHeight >= Style.font.body + Style.font.caption + Style.space(7)
    readonly property bool annotated: active && (hasLunar || subscribed)
    readonly property var holidays: request.result.events ?? {}
    property string selected: ""
    property string hovered: ""
    onFirstDayChanged: resetDay()
    onActiveChanged: resetDay()

    function resetDay() {
        selected = ""
        hovered = ""
        reveal.stop()
    }

    function selectDay(key) {
        hovered = ""
        selected = key
        reveal.restart()
    }

    Timer { id: reveal; interval: 5000 }

    CalendarRequest {
        id: request
        query: skin.active && skin.subscribed && skin.firstDay ? {
            start: skin.firstDay, language: skin.strings.language,
            countries: skin.options.countries, url: skin.options.url
        } : null
    }

    function describe(day) {
        if (!day) return ""
        const date = new Date(day.year, day.month, day.day, 12)
        const parts = [date.toLocaleDateString(Qt.locale(I18n.formatLocale), I18n.t("clock.dayMonthFormat"))]
        if (hasLunar) {
            const lunar = Lunar.lunar(day.year, day.month, day.day)
            if (lunar) parts.push(Options.lunarDate(lunar, strings, false))
        }
        return parts.concat(holidays[day.key] ?? []).join(" · ")
    }

    readonly property Item currentDay: {
        if (!annotated) return null
        return days.find(cell => cell.modelData.key === (hovered || selected))
            ?? days.find(cell => cell.modelData.inMonth && cell.modelData.today)
            ?? days.find(cell => cell.modelData.inMonth && holidays[cell.modelData.key])
            ?? days.find(cell => cell.modelData.inMonth) ?? null
    }

    Connections {
        target: skin.content
        enabled: skin.annotated
        ignoreUnknownSignals: true
        function onTextKey(text, modifiers) {
            if (text !== "+" && text !== "-") return
            const index = skin.days.indexOf(skin.currentDay)
            const count = skin.days.length
            if (index < 0) return
            skin.selectDay(skin.days[(index + (text === "+" ? 1 : -1) + count) % count].modelData.key)
        }
    }

    // Leave the month label and both arrows on screen. Measure the fixed
    // controls independently of the grid so resizing never feeds back
    // through the panel's implicit height.
    readonly property int rowHeight: {
        const column = grid?.parent?.parent
        const normal = Style.space(34)
        if (!column || !header || !weeks.length || availableHeight <= 0) return normal
        let reserved = grid.y + header.height + grid.spacing * weeks.length
        for (const section of column.children) {
            if (section.visible && section !== grid.parent) reserved += section.height + column.spacing
        }
        return Math.min(normal, Math.max(Style.font.body + Style.space(5),
            Math.floor((availableHeight - reserved) / weeks.length)))
    }
    readonly property int dayWidth: {
        const normal = Style.space(52)
        if (!content?.width || !header || header.children.length < 2) return normal
        const gutter = header.children[0].width + header.children[1].width + 8 * header.spacing
        // The navigation arrows extend eight units past each grid edge.
        return Math.min(normal, Math.max(Style.space(32), Math.floor((content.width - gutter - Style.space(20)) / 7)))
    }
    Instantiator {
        model: ScriptModel {
            readonly property var rows: skin.rowHeight < Style.space(34) ? skin.cells : []
            function sync() { values = rows }
            onRowsChanged: Qt.callLater(sync)
        }
        delegate: Binding {
            required property var modelData
            target: modelData
            property: "height"
            value: skin.rowHeight
        }
    }
    Instantiator {
        model: ScriptModel {
            readonly property var dates: skin.dayWidth < Style.space(52)
                ? skin.days.concat(skin.header?.children.filter(item => item instanceof Text) ?? []) : []
            function sync() { values = dates }
            onDatesChanged: Qt.callLater(sync)
        }
        delegate: Binding {
            required property var modelData
            target: modelData
            property: "width"
            value: skin.dayWidth
        }
    }
    Rectangle {
        parent: skin.grid?.parent ?? null
        z: -1
        x: (skin.grid?.x ?? 0) - Style.space(K1.gap)
        y: (skin.grid?.y ?? 0) - Style.space(K1.gap)
        width: (skin.grid?.width ?? 0) + 2 * Style.space(K1.gap)
        height: (skin.grid?.height ?? 0) + Style.space(K1.inset)
        color: K1.paper
        border.color: K1.field
        Rectangle {
            anchors { left: parent.left; right: parent.right; margins: 1 }
            y: 1
            height: Style.space(23)
            color: K1.active
        }
    }

    Instantiator {
        model: ScriptModel {
            readonly property var days: skin.days.filter(day => !day.modelData.inMonth)
            function sync() { values = days }
            onDaysChanged: Qt.callLater(sync)
        }
        delegate: Binding {
            required property var modelData
            target: modelData?.children.find(child => child instanceof Text) ?? null
            property: "color"
            value: K1.disabled
        }
    }

    readonly property Item today: days.find(day => day.modelData.today) ?? null
    Instantiator {
        model: skin.active && !skin.annotated ? skin.days : []
        delegate: Item {
            required property var modelData
            parent: modelData
            anchors.fill: parent
            Accessible.role: Accessible.StaticText
            Accessible.name: skin.describe(modelData?.modelData)
        }
    }
    Instantiator {
        model: ScriptModel {
            readonly property var dates: skin.annotated ? skin.days : []
            function sync() { values = dates }
            onDatesChanged: Qt.callLater(sync)
        }
        delegate: Item {
            id: cell
            required property var modelData
            readonly property var day: modelData?.modelData
            readonly property var lunar: skin.twoLines && day ? Lunar.lunar(day.year, day.month, day.day) : null
            readonly property bool holiday: !!skin.holidays[day?.key]
            parent: modelData
            anchors.fill: parent
            Accessible.role: Accessible.Button
            Accessible.name: skin.describe(day)
            Accessible.selectable: true
            Accessible.selected: !!day && skin.selected === day.key
            Accessible.onPressAction: if (skin.active && visible && enabled && day) skin.selectDay(day.key)

            Binding {
                target: cell.modelData?.children.find(child => child instanceof Text) ?? null
                property: "anchors.verticalCenterOffset"
                value: cell.lunar ? -Math.round(Style.font.caption * 0.65) : 0
            }
            Rectangle {
                anchors.fill: parent
                visible: skin.currentDay === cell.modelData && !!(skin.hovered || skin.selected)
                color: K1.mark
                border.color: K1.accent
            }
            Text {
                anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                width: parent.width
                height: Math.round(Style.font.caption * 1.55)
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                font.family: Style.font.family
                font.pixelSize: Style.font.caption
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Math.max(1, Style.font.caption - 2)
                textFormat: Text.PlainText
                text: Options.lunarDate(cell.lunar, skin.strings, true)
                color: !cell.day?.inMonth ? K1.disabled : cell.holiday ? K1.danger : K1.railText
            }
            Rectangle {
                visible: cell.holiday
                anchors { right: parent.right; top: parent.top; margins: Style.space(2) }
                width: Style.space(6)
                height: width
                radius: width / 2
                color: cell.day?.inMonth ? K1.danger : K1.calendarHoliday
            }
            HoverHandler {
                onHoveredChanged: {
                    if (hovered) skin.hovered = cell.day.key
                    else if (skin.hovered === cell.day?.key) skin.hovered = ""
                }
            }
            TapHandler { onTapped: skin.selectDay(cell.day.key) }
        }
    }

    Column {
        id: details
        parent: skin.grid?.parent?.parent ?? null
        visible: !!skin.currentDay
        width: skin.grid?.width ?? 0
        x: ((parent?.width ?? 0) - width) / 2
        readonly property string status: request.result.status ?? ""
        Text {
            id: detail
            width: parent.width
            text: skin.describe(skin.currentDay?.modelData)
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: K1.activeText
            elide: Text.ElideRight
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            HoverHandler { id: detailHover }
            TapHandler { onTapped: reveal.restart() }
            LunaTip {
                visible: details.visible && (detailHover.hovered || (detail.truncated && (reveal.running || !!skin.hovered)))
                text: detail.text + "\n" + skin.strings.t("calendar.keys")
            }
        }
        Text {
            id: notice
            visible: !!text
            width: parent.width
            text: {
                if (!details.status) return ""
                const message = skin.strings.t("calendar." + details.status)
                const sources = request.result.sources?.map(code => code || skin.strings.t("calendar.url"))
                return sources?.length ? message + " " + sources.join(", ") : message
            }
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            font.family: Style.font.family
            font.pixelSize: Style.font.bodySmall
            color: details.status === "loading" ? K1.railText : K1.warning
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            HoverHandler { id: noticeHover }
            TapHandler { onTapped: noticeTip.show(notice.text) }
            LunaTip {
                id: noticeTip
                visible: notice.truncated && noticeHover.hovered
                text: notice.text
            }
        }
    }

    Binding { target: skin.today; property: "border.width"; value: 0 }
    Canvas {
        parent: skin.today
        anchors.centerIn: parent
        width: Math.min(Style.space(skin.twoLines ? 48 : 32), skin.dayWidth)
        height: skin.twoLines ? skin.rowHeight + 1 : Math.min(Style.space(25), skin.rowHeight + 1)
        onParentChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const pen = getContext("2d")
            pen.clearRect(0, 0, width, height)
            pen.strokeStyle = K1.danger
            pen.lineWidth = 1.5
            pen.beginPath()
            pen.ellipse(1, 1, width - 2, height - 2)
            pen.stroke()
        }
    }

    Instantiator {
        model: skin.calendar.meters
        delegate: BorderImage {
            id: track
            required property var modelData
            parent: modelData
            anchors.centerIn: parent
            width: parent?.width ?? 0
            height: Style.space(15)
            source: "../k1/controls/progresstrack.png"
            border { left: 4; right: 4; top: 3; bottom: 3 }
            smooth: false
            Image {
                x: Style.space(3)
                y: x
                height: parent.height - 2 * y
                width: Math.max(0, Math.round((track.width - 2 * x)
                    * (track.modelData?.children[0]?.width ?? 0) / Math.max(1, track.width)))
                source: "../k1/controls/progresschunk.png"
                fillMode: Image.TileHorizontally
                smooth: false
            }
        }
    }
}
