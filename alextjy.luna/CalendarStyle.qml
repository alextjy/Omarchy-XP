pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell
import qs.Commons

// Omarchy owns the locale, month navigation, week start and year meters.
// Follow its day delegates so the mark also moves when the date rolls over.
Item {
    id: skin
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
    Binding { target: skin.grid; property: "y"; when: skin.compact; value: Style.space(10) }
    Binding {
        target: skin.grid?.parent?.parent ?? null
        property: "spacing"
        when: skin.compact
        value: Style.space(4)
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
        x: (skin.grid?.x ?? 0) - Style.space(6)
        y: (skin.grid?.y ?? 0) - Style.space(6)
        width: (skin.grid?.width ?? 0) + Style.space(12)
        height: (skin.grid?.height ?? 0) + Style.space(10)
        color: "white"
        border.color: "#7f9db9"
        Rectangle {
            anchors { left: parent.left; right: parent.right; margins: 1 }
            y: 1
            height: Style.space(23)
            color: "#d3e5fa"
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
            value: "#808080"
        }
    }

    readonly property Item today: days.find(day => day.modelData.today) ?? null
    Binding { target: skin.today; property: "border.width"; value: 0 }
    Canvas {
        parent: skin.today
        anchors.centerIn: parent
        width: Math.min(Style.space(32), skin.dayWidth)
        height: Math.min(Style.space(25), skin.rowHeight + 1)
        onParentChanged: requestPaint()
        onPaint: {
            const pen = getContext("2d")
            pen.clearRect(0, 0, width, height)
            pen.strokeStyle = "#c00000"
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
            source: "files/art/progresstrack.png"
            border { left: 4; right: 4; top: 3; bottom: 3 }
            smooth: false
            Image {
                x: Style.space(3)
                y: x
                height: parent.height - 2 * y
                width: Math.max(0, Math.round((track.width - 2 * x)
                    * (track.modelData?.children[0]?.width ?? 0) / Math.max(1, track.width)))
                source: "files/art/progresschunk.png"
                fillMode: Image.TileHorizontally
                smooth: false
            }
        }
    }
}
