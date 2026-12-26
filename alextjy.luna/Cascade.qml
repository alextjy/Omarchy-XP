pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "Artwork.js" as Artwork
import "../k1/qml/Tokens.js" as K1
import qs.Commons

// One surface for the entire cascade. Menu coordinates are local to this
// surface, so branches can flip left or grow upwards at a screen edge.
Item {
    id: tree
    required property var rowsFor
    required property var strings
    property var appLibrary: null
    property var waitingFor: null
    property bool programs: false
    property bool hoverMenus: true
    property bool keyboard: false
    // A numeric Repeater model destroys every ancestor when its count
    // changes. Append/remove only the branch that actually changed.
    ListModel { id: levels }
    readonly property int depth: levels.count
    function branchAt(index) { return index >= 0 && index < depth ? levels.get(index) : null }
    function sameRows(previous, next) {
        return previous.length === next.length && previous.every((row, i) => {
            const keys = Object.keys(row)
            return keys.length === Object.keys(next[i]).length && keys.every(key => row[key] === next[i][key])
        })
    }
    readonly property int lineHeight: Style.space(programs ? K1.navHeight : K1.buttonHeight)
    readonly property int iconSize: Style.space(programs ? 22 : 16)
    FontMetrics {
        id: regular
        font.family: Style.font.family
        font.pixelSize: Style.font.body
    }
    FontMetrics {
        id: bold
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        font.bold: true
    }
    // A scrolled or resized row can enter a stationary pointer. Only real
    // pointer movement should replace a keyboard selection.
    HoverHandler {
        // Watch the shared surface. A full-screen hover target here
        // would cover the Start menu buttons underneath the cascade.
        parent: tree.parent
        blocking: false
        readonly property point position: point.position
        onPositionChanged: if (hovered) tree.keyboard = false
    }
    signal opening(string id)
    signal picked(var row, rect bounds)
    signal returned()

    function show(depth, id, x, y, left, fromKeys = false) {
        keyboard = fromKeys
        if (branchAt(depth)?.route === id) {
            trim(depth + 1)
            levels.set(depth, {anchorX: x, anchorY: y, leftEdge: left, selectFirst: fromKeys})
            if (fromKeys) panels.itemAt(depth)?.selectEdge(1)
            return
        }
        opening(id)
        trim(depth)
        levels.append({route: id, anchorX: x, anchorY: y, leftEdge: left, selectFirst: fromKeys})
    }

    function trim(depth) {
        if (levels.count > depth) levels.remove(depth, levels.count - depth)
    }

    function handleKey(event) {
        const last = depth - 1
        if (last < 0) return false
        keyboard = true
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Escape) {
            if (!programs && last === 0) return false
            const id = branchAt(last).route
            trim(last)
            if (last === 0) returned()
            else panels.itemAt(last - 1)?.selectParent(id)
            return true
        }
        return panels.itemAt(last)?.handleKey(event) ?? false
    }

    Repeater {
        id: panels
        model: levels
        delegate: Rectangle {
            id: panel
            Accessible.role: Accessible.PopupMenu
            required property int index
            required property string route
            required property real anchorX
            required property real anchorY
            required property real leftEdge
            required property bool selectFirst
            readonly property var sourceRows: waiting ? [] : tree.rowsFor(route)
            property var rows: []
            readonly property bool waiting: !!tree.waitingFor && tree.waitingFor(route)
            // Provider updates also invalidate parent bindings. Do not
            // reset a live ListView or its hover timer for identical rows.
            onSourceRowsChanged: {
                if (tree.sameRows(rows, sourceRows)) return
                const previous = rows[list.currentIndex]?.id
                rows = sourceRows
                if (previous && tree.keyboard)
                    list.currentIndex = rows.findIndex(row => row.id === previous && !row.disabled)
                Qt.callLater(reveal)
            }
            Component.onCompleted: Qt.callLater(reveal)
            onWaitingChanged: if (!waiting) Qt.callLater(reveal)
            readonly property int separatorHeight: Style.space(K1.gap)
            readonly property int separators: rows.filter(row => row.separator).length
            readonly property int naturalHeight: (rows.length - separators) * tree.lineHeight
                + separators * separatorHeight + 6
            readonly property bool overflow: naturalHeight > tree.height
            readonly property int arrowHeight: overflow ? Math.min(Style.space(17), Math.floor(height / 4)) : 0
            readonly property int gutter: Style.space(tree.programs ? 36 : rows.some(row => row.art || row.snapIcon !== undefined) ? 26 : 20)
            readonly property int wantedWidth: {
                const limit = Style.space(tree.programs ? 460 : 360)
                let size = Style.space(tree.programs ? 232 : index === 0 ? 166 : 155)
                for (const row of rows) {
                    if (row.separator) continue
                    const metrics = row.bold ? bold : regular
                    const text = metrics.advanceWidth(row.label || "") + metrics.advanceWidth(row.hint || "")
                    size = Math.max(size, gutter + Math.ceil(text) + Style.space(26) + 6)
                    if (size >= limit) return limit
                }
                return size
            }
            width: Math.min(tree.width, wantedWidth)
            height: {
                if (!overflow) return Math.min(tree.height, Math.max(tree.lineHeight + 6, naturalHeight))
                const chrome = 2 * Style.space(17) + 6
                const lines = Math.floor((tree.height - chrome) / tree.lineHeight)
                return lines > 0 && !separators ? lines * tree.lineHeight + chrome : tree.height
            }
            x: {
                if (anchorX + width <= tree.width) return Math.max(0, anchorX)
                if (leftEdge >= width) return leftEdge - width
                return tree.width - anchorX >= leftEdge ? tree.width - width : 0
            }
            y: Math.max(0, Math.min(route === "task" ? anchorY - height : anchorY, tree.height - height))
            color: K1.paper
            border.color: tree.programs ? K1.accent : K1.field
            z: index + 1
            property bool revealed: false
            opacity: 0
            enabled: revealed
            layer.enabled: appear.running
            function reveal() {
                if (index < 0) return
                if (selectFirst && tree.keyboard && list.currentIndex < 0 && !waiting) selectEdge(1)
                if (revealed) return
                revealed = true
                if (appear.duration && !tree.keyboard) appear.start()
                else opacity = 1
            }
            NumberAnimation {
                id: appear
                target: panel
                property: "opacity"
                from: 0
                to: 1
                duration: Style.duration(K1.localMs)
            }

            function choose(row, top, fromKeys = false) {
                if (waiting || !row || row.disabled || row.separator) return
                if (row.submenu) {
                    tree.show(index + 1, row.submenu, x + width - 3, top - 3, x + 3, fromKeys)
                    return
                }
                const selected = Object.assign({gutter}, row)
                if (tree.programs) {
                    const line = list.currentItem
                    const icon = line?.modelData === row ? line.launchIcon : null
                    if (icon) selected.iconBounds = icon.mapToItem(null, 0, 0, icon.width, icon.height)
                }
                tree.picked(selected, tree.mapToItem(null, x + 3, top, width - 6, tree.lineHeight))
            }

            function selectNext(start, step, letter = "") {
                for (let n = 0; n < rows.length; n++) {
                    const i = (start + n * step + rows.length) % rows.length
                    const row = rows[i]
                    if (row.disabled || row.separator) continue
                    if (letter && !row.label.toLowerCase().startsWith(letter)) continue
                    list.currentIndex = i
                    list.positionViewAtIndex(i, ListView.Contain)
                    return
                }
            }

            function selectEdge(step) {
                selectNext(step > 0 ? 0 : rows.length - 1, step)
            }

            function selectParent(route) {
                const parentRow = rows.findIndex(row => row.submenu === route && !row.disabled)
                if (parentRow >= 0) list.currentIndex = parentRow
            }

            function handleKey(event) {
                const key = event.key
                if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier))
                    return false
                if (waiting) return true
                if (appear.running) appear.complete()
                if (!revealed && selectFirst && list.currentIndex < 0) selectEdge(1)
                const letter = event.text >= " " ? event.text.toLowerCase() : ""
                if (!tree.programs && letter) {
                    const index = rows.findIndex(row => row.accelerator === letter && !row.disabled)
                    if (index >= 0) {
                        list.currentIndex = index
                        choose(rows[index], list.itemAtIndex(index)?.mapToItem(tree, 0, 0).y ?? y, true)
                        return true
                    }
                }
                if ([Qt.Key_Return, Qt.Key_Enter, Qt.Key_Right, Qt.Key_Space].includes(key)) {
                    const row = rows[list.currentIndex]
                    if (row && (key !== Qt.Key_Right || row.submenu))
                        choose(row, list.currentItem?.mapToItem(tree, 0, 0).y ?? y, true)
                    return true
                }
                if (key === Qt.Key_Home || key === Qt.Key_End) {
                    selectEdge(key === Qt.Key_Home ? 1 : -1)
                    return true
                }
                const step = key === Qt.Key_Up || key === Qt.Key_PageUp ? -1 : 1
                if (key === Qt.Key_PageUp || key === Qt.Key_PageDown) {
                    const page = Math.max(1, Math.floor(list.height / tree.lineHeight) - 1)
                    const start = Math.max(0, Math.min(rows.length - 1, list.currentIndex + step * page))
                    selectNext(start, start === 0 ? 1 : start === rows.length - 1 ? -1 : step)
                    return true
                }
                if (key !== Qt.Key_Up && key !== Qt.Key_Down && !letter) return false
                if (list.currentIndex < 0 && step < 0) selectEdge(-1)
                else selectNext(list.currentIndex + step, step, letter)
                return true
            }

            Repeater {
                model: 4
                delegate: Rectangle {
                    required property int index
                    z: -1
                    x: index + 1
                    y: x
                    width: panel.width
                    height: panel.height
                    color: Qt.alpha(K1.black, 0.14)
                }
            }

            MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
            Repeater {
                model: panel.overflow ? 2 : 0
                delegate: Rectangle {
                    id: scrollArrow
                    required property int index
                    readonly property bool up: index === 0
                    readonly property bool hot: enabled && hover.containsMouse && !tree.keyboard
                    enabled: up ? !list.atYBeginning : !list.atYEnd
                    x: 3
                    y: up ? 3 : panel.height - 3 - height
                    width: panel.width - 6
                    height: panel.arrowHeight
                    color: hot ? K1.mark : K1.paper

                    Accessible.role: Accessible.Button
                    Accessible.name: tree.strings.t(up ? "previous" : "next")
                    Accessible.onPressAction: if (visible && enabled) advance()

                    function advance() {
                        tree.trim(panel.index + 1)
                        list.currentIndex = -1
                        const next = list.contentY + (up ? -tree.lineHeight : tree.lineHeight)
                        list.contentY = Math.max(list.originY, Math.min(next, list.originY + list.contentHeight - list.height))
                    }
                    Column {
                        anchors.centerIn: parent
                        rotation: scrollArrow.up ? 0 : 180
                        Repeater {
                            model: 4
                            delegate: Rectangle {
                                required property int index
                                x: Math.floor((Style.space(7) - width) / 2)
                                width: Style.space(1 + 2 * index)
                                height: Style.space(1)
                                color: !scrollArrow.enabled ? K1.disabled : scrollArrow.hot ? K1.selectedText : K1.text
                            }
                        }
                    }
                    MouseArea {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        onPressed: {
                            tree.keyboard = false
                            scrollArrow.advance()
                        }
                    }
                    Timer {
                        interval: hover.pressed ? 65 : 110
                        repeat: true
                        running: scrollArrow.hot
                        onTriggered: scrollArrow.advance()
                    }
                }
            }
            Text {
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                visible: !panel.rows.length
                anchors.centerIn: parent
                text: tree.strings.t(panel.waiting ? "loading" : "emptyMenu")
                textFormat: Text.PlainText
                color: K1.muted
                font: regular.font
            }
            ListView {
                id: list
                LunaScrollInput { viewport: list }
                anchors.fill: parent
                anchors.margins: 3
                anchors.topMargin: panel.arrowHeight + 3
                anchors.bottomMargin: panel.arrowHeight + 3
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: panel.rows
                currentIndex: -1
                snapMode: panel.separators ? ListView.NoSnap : ListView.SnapToItem
                highlightMoveDuration: 0
                onMovementStarted: {
                    tree.keyboard = false
                    tree.trim(panel.index + 1)
                }
                delegate: Rectangle {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property bool active: !modelData.disabled && !modelData.separator
                        && (list.currentIndex === index || (list.currentIndex < 0 && !!modelData.submenu
                            && tree.branchAt(panel.index + 1)?.route === modelData.submenu))
                    readonly property color ink: modelData.disabled ? K1.disabled : active ? K1.selectedText : K1.text
                    readonly property Item launchIcon: modelData.app ? appIcon : modelData.art ? artIcon : null
                    width: list.width
                    height: modelData.separator ? panel.separatorHeight : tree.lineHeight
                    color: active ? tree.keyboard ? K1.mark : K1.hover : "transparent"
                    Rectangle {
                        visible: line.active && tree.keyboard
                        width: Style.space(K1.stripe)
                        height: parent.height
                        color: K1.accent
                    }

                    // Keep hover and delayed submenu dismissal active even on disabled rows.
                    Item {
                        anchors.fill: parent
                        enabled: !line.modelData.disabled && !line.modelData.separator
                        Accessible.role: Accessible.MenuItem
                        Accessible.name: caption.text
                        Accessible.description: hint.text
                        Accessible.focused: line.active && tree.keyboard && panel.index === tree.depth - 1
                        Accessible.checkable: line.modelData.radio !== undefined || line.modelData.check !== undefined
                        Accessible.checked: !!line.modelData.check || !!line.modelData.radio
                        Accessible.expandable: !!line.modelData.submenu
                        Accessible.expanded: !!line.modelData.submenu
                            && tree.branchAt(panel.index + 1)?.route === line.modelData.submenu
                        Accessible.ignored: !!line.modelData.separator
                        Accessible.onPressAction: {
                            if (!visible || !enabled || line.index < 0) return
                            list.currentIndex = line.index
                            list.positionViewAtIndex(line.index, ListView.Contain)
                            panel.choose(line.modelData, line.mapToItem(tree, 0, 0).y, true)
                        }
                    }
                    Rectangle {
                        visible: !!line.modelData.separator
                        anchors.centerIn: parent
                        height: 1
                        width: parent.width - 4
                        color: K1.rule
                    }
                    AppIcon {
                        id: appIcon
                        appLibrary: tree.appLibrary
                        visible: !!line.modelData.app
                        entry: line.modelData.app ?? null
                        x: Style.space(tree.programs ? 6 : 4)
                        width: tree.iconSize
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Image {
                        id: artIcon
                        visible: !!line.modelData.art
                        source: visible ? Artwork.source(line.modelData.art) : ""
                        x: Style.space(tree.programs ? 6 : 4)
                        width: tree.iconSize
                        height: width
                        mipmap: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Image {
                        visible: line.modelData.glyph !== undefined
                        source: visible ? "../k1/controls/menu.png" : ""
                        sourceClipRect: Qt.rect((line.modelData.glyph ?? 0) * 13,
                            (line.modelData.disabled ? 2 : 0) * 13, 13, 13)
                        x: Style.space(1)
                        width: Style.space(13)
                        height: width
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Loader {
                        active: line.modelData.snapIcon !== undefined
                        x: Style.space(4)
                        anchors.verticalCenter: parent.verticalCenter
                        sourceComponent: Image {
                            source: "../k1/controls/gesture-buttons.png"
                            sourceClipRect: Qt.rect(line.modelData.snapIcon * 21, 0, 21, 21)
                            width: Style.space(15)
                            height: width
                            opacity: line.modelData.disabled ? 0.45 : 1
                        }
                    }
                    Rectangle {
                        visible: !!line.modelData.radio
                        x: Style.space(6)
                        anchors.verticalCenter: parent.verticalCenter
                        width: Style.space(5)
                        height: width
                        radius: width / 2
                        color: line.ink
                    }
                    Text {
                        Accessible.ignored: true
                        visible: !!line.modelData.check
                        x: Style.space(3)
                        anchors.verticalCenter: parent.verticalCenter
                        text: "✓"
                        color: line.ink
                        font.family: Style.font.family
                        font.pixelSize: Style.font.body
                    }
                    Text {
                        id: caption
                        Accessible.ignored: true
                        x: panel.gutter
                        width: Math.max(0, parent.width - x - Style.space(20) - hint.width)
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.modelData.label || ""
                        textFormat: Text.PlainText
                        font.family: Style.font.family
                        font.pixelSize: Style.font.body
                        font.bold: !!line.modelData.bold
                        elide: Text.ElideRight
                        color: line.ink
                        Loader {
                            active: !tree.programs && tree.keyboard && !!line.modelData.accelerator
                            sourceComponent: Rectangle {
                                readonly property int at: caption.text.toLowerCase().indexOf(line.modelData.accelerator)
                                FontMetrics { id: metrics; font: caption.font }
                                visible: at >= 0 && x + width <= caption.width
                                x: Math.round(metrics.advanceWidth(caption.text.slice(0, at)))
                                y: Math.round(caption.baselineOffset + 1)
                                width: Math.ceil(metrics.advanceWidth(caption.text.charAt(at)))
                                height: 1
                                color: caption.color
                            }
                        }
                        LunaTip {
                            visible: caption.truncated && mouse.containsMouse && !tree.keyboard && !line.modelData.submenu
                            text: caption.text
                        }
                    }
                    Text {
                        id: hint
                        Accessible.ignored: true
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.right: parent.right
                        anchors.rightMargin: Style.space(K1.group)
                        text: line.modelData.hint || ""
                        width: Math.min(implicitWidth, parent.width * 0.4)
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.bold: !!line.modelData.bold
                        color: line.ink
                        font.family: Style.font.family
                        font.pixelSize: Style.font.body
                    }
                    Image {
                        visible: tree.programs && !!line.modelData.submenu
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.right: parent.right
                        anchors.rightMargin: Style.space(K1.tight)
                        source: "../k1/controls/more.png"
                        width: Style.space(6)
                        height: Style.space(9)
                        mipmap: true
                    }
                    Canvas {
                        visible: !tree.programs && !!line.modelData.submenu
                        anchors.right: parent.right
                        anchors.rightMargin: Style.space(K1.gap)
                        anchors.verticalCenter: parent.verticalCenter
                        width: Style.space(4)
                        height: Style.space(7)
                        property color ink: line.ink
                        onInkChanged: requestPaint()
                        onPaint: {
                            const pen = getContext("2d")
                            pen.clearRect(0, 0, width, height)
                            pen.fillStyle = ink
                            pen.beginPath()
                            pen.moveTo(0, 0)
                            pen.lineTo(width, height / 2)
                            pen.lineTo(0, height)
                            pen.fill()
                        }
                    }
                    Timer {
                        interval: 400
                        running: tree.hoverMenus && !tree.keyboard && mouse.containsMouse
                            && panel.revealed && panel.index >= 0 && !list.moving
                        onTriggered: {
                            if (line.modelData.submenu && !line.modelData.disabled)
                                panel.choose(line.modelData, line.mapToItem(tree, 0, 0).y)
                            else tree.trim(panel.index + 1)
                        }
                    }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        // The row can receive its enter event before the
                        // cascade sees the motion that ends keyboard mode.
                        readonly property bool pointing: containsMouse && !tree.keyboard && !list.moving
                        onPointingChanged: {
                            if (pointing) list.currentIndex = line.index
                            else if (!tree.keyboard && list.currentIndex === line.index) list.currentIndex = -1
                        }
                        onPressed: {
                            tree.keyboard = false
                            list.currentIndex = line.index
                        }
                        onClicked: panel.choose(line.modelData, line.mapToItem(tree, 0, 0).y)
                    }
                }
            }
        }
    }
}
