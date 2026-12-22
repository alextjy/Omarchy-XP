pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import qs.Commons
import "Artwork.js" as Artwork
import "DesktopLayout.js" as DesktopLayout
import "DesktopDrop.js" as Drop

Item {
    id: view
    required property var items
    readonly property alias visibleItems: cells.model
    required property var appLibrary
    required property var preferences
    required property var fileModel
    required property DesktopLocations locations
    required property Item overlayKeyTarget
    required property bool showing
    required property bool primary
    required property bool ready
    property var selection: []
    property var shelf
    readonly property bool acceptsActions: visible && enabled && !!Window.window?.visible
        && !overlayKeyTarget && !surface.pressState
    Accessible.role: Accessible.List
    Accessible.ignored: !!overlayKeyTarget
    Accessible.onPressAction: if (acceptsActions) surface.keyboardMenu()
    Accessible.onScrollLeftAction: if (acceptsActions) surface.scrollColumns(-1)
    Accessible.onScrollRightAction: if (acceptsActions) surface.scrollColumns(1)
    readonly property var chosen: {
        const keys = new Set(selection)
        return items.filter(item => keys.has(item.key))
    }
    readonly property int margin: Style.space(2)
    readonly property int iconSize: Style.space(preferences.largeIcons ? 48 : 32)
    readonly property int standardCell: iconSize + Style.space(43)
    readonly property var horizontal: DesktopLayout.gridAxis(width - 2 * margin, standardCell,
        iconSize + Style.space(16), preferences.iconColumns)
    readonly property var vertical: DesktopLayout.gridAxis(height - 2 * margin, standardCell,
        iconSize + Math.ceil(lineMetrics.height * 2) + Style.space(9), preferences.iconRows)
    readonly property int cellWidth: horizontal.step
    readonly property int cellHeight: vertical.step
    readonly property var layout: DesktopLayout.place(items, preferences.autoArrange ? null : preferences.positions,
        width - 2 * margin, height - 2 * margin, cellWidth, cellHeight, preferences.alignToGrid,
        preferences.values.positions === undefined && !preferences.order.length && !preferences.sortMode,
        horizontal.count, vertical.count)
    FontMetrics {
        id: lineMetrics
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        font.hintingPreference: Font.PreferVerticalHinting
    }
    onLayoutChanged: surface.hideTip()
    onShowingChanged: if (!showing) resetSelection()

    function resetSelection() {
        surface.cancel()
        surface.hideTip()
        surface.focusKey = surface.mark = surface.prefix = ""
        selection = []
    }
    onCellWidthChanged: surface.cancel()
    onCellHeightChanged: surface.cancel()

    // Save new arrivals too. Otherwise deleting a file or inserting an
    // alphabetically earlier one would shift every unsaved desktop icon.
    Timer {
        interval: 100
        readonly property var next: view.primary && view.ready && !view.preferences.autoArrange
            && view.width > 0 && view.height > 0 ? view.layout.storedCells : null
        property bool pending: false
        running: pending && !surface.selecting && !view.fileModel.busy && !view.incoming
        onNextChanged: {
            pending = !!next
            if (running) restart()
        }
        onTriggered: {
            if (needsSave()) view.preferences.update({positions: next})
            // A write rebuilds the layout synchronously. A click alone should
            // never retry a failed write.
            pending = false
        }
        function needsSave() {
            // A pristine desktop has deterministic system slots.
            if (view.preferences.values.positions === undefined && view.items.every(item => item.system)) return false
            const saved = view.preferences.positions
            return Object.keys(saved).length !== view.items.length || view.items.some(({key}) =>
                saved[key]?.column !== next[key].column || saved[key]?.row !== next[key].row
                || saved[key]?.x !== next[key].x || saved[key]?.y !== next[key].y)
        }
    }
    readonly property int scrollEnd: Math.max(0, layout.width + 2 * margin - width)
    property int scrollX: 0
    onScrollXChanged: surface.hideTip()
    onScrollEndChanged: scrollX = Math.min(scrollX, scrollEnd)
    signal activate(var item)
    signal escapePressed()
    signal menu(var item, point position, bool fromKeys)
    signal dropMenu(var request, point position)
    signal linkFiles(var paths, point position)
    signal command(string action)

    function artwork(item) {
        if (item.system) return "files/art/" + item.art + ".png"
        if (item.art === "folder") return locations.folderArtwork(item.path || item.link)
        return item.art ? Artwork.source(item.art) : ""
    }

    function finishDrop(request, action) {
        const result = Drop.resolve(request, action, layout, items, preferences.autoArrange, fileModel.directory)
        if (!result) return
        if (result.patch) preferences.update(result.patch)
        else if (result.command === "delete") fileModel.transfer("delete", request.paths)
        else {
            const position = Qt.point(result.x + grid.x + cellWidth / 2, result.y + grid.y + iconSize / 2)
            if (result.shortcut) linkFiles(request.paths, position)
            else fileModel.transfer(result.command, result.args, position)
        }
    }

    property var incoming: null
    function imported(paths, position, sources = []) {
        const prefix = fileModel.directory + "/"
        const keys = paths.filter(path => path.startsWith(prefix) && !path.slice(prefix.length).includes("/"))
            .map(path => "file:" + path.slice(prefix.length))
        if (keys.length) inserted(keys, position, sources.map(path => "file:" + path.slice(prefix.length)))
    }

    function inserted(keys, position, sources = []) {
        incoming = keys.length ? {keys, position, sources} : null
        expire.restart()
        Qt.callLater(selectIncoming)
    }
    Timer { id: expire; interval: 3000; onTriggered: view.incoming = null }

    function renamed(before, after, oldAlias, newAlias) {
        const oldKey = "file:" + before.slice(fileModel.directory.length + 1)
        const newKey = "file:" + after.slice(fileModel.directory.length + 1)
        const positions = Object.assign({}, preferences.positions)
        const renamedKeys = {[oldKey]: newKey}
        if (oldAlias) renamedKeys["app:" + oldAlias] = "app:" + newAlias
        for (const key in renamedKeys) {
            if (!(key in positions)) continue
            positions[renamedKeys[key]] = positions[key]
            delete positions[key]
        }
        const order = preferences.order.map(key => renamedKeys[key] ?? key)
        preferences.update({positions, order})
        imported([after], Qt.point(-1, -1))
    }

    function selectItems(keys) {
        selection = keys
        surface.focusKey = surface.mark = keys[0]
        surface.reveal(keys[0])
    }

    function selectIncoming() {
        if (!incoming || !incoming.keys.every(key => layout.cells[key])) return
        const {keys, position, sources} = incoming
        incoming = null
        expire.stop()
        if (!preferences.autoArrange && (position.x >= 0 || sources.length)) {
            const x = Math.round(position.x - grid.x - cellWidth / 2)
            const y = Math.round(position.y - grid.y - iconSize / 2)
            const source = layout.positions[sources[0]]
            const positions = sources.length === keys.length && sources.every(key => layout.cells[key])
                ? DesktopLayout.move(layout, keys, x - source.x, y - source.y, sources)
                : DesktopLayout.insert(layout, keys, x, y)
            preferences.update({positions, sortMode: ""})
        }
        // A transfer finishing during another grab must not replace its sources.
        if (!surface.selecting && showing) selectItems(keys)
    }

    onItemsChanged: {
        const keys = new Set(items.map(item => item.key))
        selection = selection.filter(key => keys.has(key))
        if (!keys.has(surface.focusKey)) surface.focusKey = ""
        if (!keys.has(surface.mark)) surface.mark = ""
        if (surface.gesture) surface.reconcile(keys)
        if (incoming) Qt.callLater(selectIncoming)
    }

    Item {
        id: grid
        x: view.margin - view.scrollX
        y: view.margin
        width: view.layout.width
        height: view.height - 2 * view.margin
    }

    Repeater {
        id: cells
        parent: grid
        // Keep off-screen columns out of the scene on crowded desktops.
        model: {
            if (!view.showing) return []
            if (!view.scrollEnd) return view.items
            return view.items.filter(item => {
                const x = grid.x + (view.layout.positions[item.key]?.x ?? 0)
                return x < view.width && x + view.cellWidth > 0
            })
        }
        delegate: Item {
            id: cell
            required property var modelData
            readonly property bool selected: view.selection.includes(modelData.key)
            readonly property var position: view.layout.positions[modelData.key]
            readonly property bool highlighted: selected || surface.destinationKey === modelData.key
            readonly property bool current: surface.focusKey === modelData.key
            readonly property bool active: surface.activeFocus || !!view.overlayKeyTarget || surface.pressed
            readonly property bool expanded: active && current && selected && !surface.dragging && !surface.rubberBand
            width: view.cellWidth
            height: view.cellHeight
            x: position?.x ?? 0
            y: position?.y ?? 0
            z: current ? 2 : selected ? 1 : 0
            Accessible.role: Accessible.ListItem
            Accessible.ignored: !!view.overlayKeyTarget
            Accessible.id: "desktop.icon." + modelData.key
            Accessible.name: modelData.name
            Accessible.description: tip.details(modelData)
            Accessible.selectable: true
            Accessible.selected: selected
            Accessible.focused: current && surface.activeFocus && !view.overlayKeyTarget
            Accessible.onPressAction: surface.openIcon(modelData)
            Accessible.onToggleAction: if (view.acceptsActions) surface.toggleSelection(modelData.key)
            Accessible.onShowOnScreenAction: if (view.acceptsActions) surface.reveal(modelData.key)

            function intersects(left, top, right, bottom) {
                const local = mapFromItem(view, left, top)
                const x2 = local.x + right - left
                const y2 = local.y + bottom - top
                return [icon, label].some(box => local.x <= box.x + box.width && x2 >= box.x
                    && local.y <= box.y + box.height && y2 >= box.y)
            }

            Item {
                id: icon
                anchors.horizontalCenter: parent.horizontalCenter
                y: Style.space(2)
                width: view.iconSize
                height: width
                opacity: cell.modelData.path && view.fileModel.cutPaths.includes(cell.modelData.path) ? 0.5 : 1
                layer.enabled: cell.highlighted && cell.active && GraphicsInfo.api !== GraphicsInfo.Software
                layer.effect: MultiEffect {
                    colorization: 0.65
                    colorizationColor: "#316ac5"
                }
                AppIcon {
                    appLibrary: view.appLibrary
                    visible: !!cell.modelData.entry
                    entry: cell.modelData.entry ?? null
                    width: parent.width
                }
                Image {
                    anchors.fill: parent
                    visible: preview.status !== Image.Ready
                    source: view.artwork(cell.modelData)
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }
                Rectangle {
                    anchors.centerIn: parent
                    visible: preview.status === Image.Ready
                    width: preview.paintedWidth + 4
                    height: preview.paintedHeight + 4
                    color: "white"
                    border.color: "#808080"
                }
                Image {
                    id: preview
                    anchors.fill: parent
                    anchors.margins: 2
                    source: view.fileModel.thumbnails[cell.modelData.mediaKey] ?? ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    mipmap: true
                }
                Image {
                    visible: !!cell.modelData.entry || !!cell.modelData.alias
                    anchors.bottom: parent.bottom
                    width: Style.space(11)
                    height: width
                    smooth: false
                    source: "art/arrow.png"
                }
            }

            Rectangle {
                id: label
                // At the bottom of the screen, wrap a selected long name
                // across a wider label instead of covering its own icon.
                readonly property var area: cell.expanded && cell.position
                    && lineMetrics.advanceWidth(caption.text) > 2 * (cell.width - Style.space(6))
                    ? DesktopLayout.captionArea(view.layout, cell.modelData.key, view.scrollX,
                        view.width - 2 * view.margin, Style.space(188)) : null
                readonly property int spaceBelow: Math.floor(((area?.height ?? cell.height) - y - 2) / lineMetrics.height)
                y: icon.y + icon.height + Style.space(4)
                x: (area?.x ?? 0) + Math.round(((area?.width ?? cell.width) - width) / 2)
                width: Math.min(caption.width + 4, Math.ceil(caption.paintedWidth) + 4)
                height: caption.height + 2
                color: !cell.highlighted ? "transparent" : cell.active ? "#316ac5" : "#ece9d8"

                Text {
                    id: caption
                    Accessible.ignored: true
                    y: 1
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: (label.area?.width ?? cell.width) - Style.space(6)
                    // Allow a short extension to wrap as a unit with its dot.
                    text: cell.modelData.path ? cell.modelData.name.replace(/(\.[^.\s]{1,6})$/, "\u200b$1") : cell.modelData.name
                    textFormat: Text.PlainText
                    color: cell.highlighted && !cell.active ? "#202020" : "white"
                    font: lineMetrics.font
                    renderType: Text.NativeRendering
                    style: cell.highlighted ? Text.Normal : Text.Outline
                    styleColor: "#cd101820"
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    maximumLineCount: Math.max(1, Math.min(label.spaceBelow, cell.expanded ? 4 : 2))
                    elide: Text.ElideRight
                }
                LunaFocus {
                    anchors.fill: parent
                    visible: cell.current && surface.activeFocus && !surface.rubberBand
                    ink: cell.highlighted ? "white" : "black"
                }
            }

            // Keep the selection visible at its source until the drop.
            Loader {
                parent: grid
                active: surface.dragging && cell.selected
                x: cell.x + icon.x + (surface.gesture?.dx ?? 0)
                y: cell.y + icon.y + (surface.gesture?.dy ?? 0)
                z: 3
                sourceComponent: ShaderEffectSource {
                    width: icon.width
                    height: icon.height
                    sourceItem: icon
                    live: false
                    opacity: 0.55
                }
            }
        }
    }

    // Keep the grab on a single surface, including the gaps inside each cell.
    MouseArea {
        id: surface
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        focus: true
        hoverEnabled: view.showing
        preventStealing: true
        // A grab owns its selection snapshot. Only a press on an icon
        // can turn a click, double-click or context menu into a drag.
        property var gesture: null
        readonly property bool selecting: gesture !== null
        readonly property point origin: gesture?.origin ?? Qt.point(0, 0)
        readonly property string anchor: gesture?.anchor ?? ""
        readonly property bool rubberBand: gesture?.phase === "band"
        readonly property bool dragging: gesture?.phase === "drag"
        readonly property string destinationKey: gesture?.destination?.key ?? ""
        property string mark: ""
        property string focusKey: ""
        cursorShape: gesture?.action === "copyHere" ? Qt.DragCopyCursor
                   : gesture?.action === "linkHere" ? Qt.DragLinkCursor : Qt.ArrowCursor

        DesktopTip { id: tip; strings: view.fileModel.strings }
        Timer { id: warm; interval: 500 }
        Timer {
            id: dwell
            interval: 500
            onTriggered: {
                if (!surface.containsMouse || surface.pressed || !view.showing) return
                const item = surface.hit(surface.mouseX, surface.mouseY)
                if (!item) return
                tip.origin = Qt.point(surface.mouseX, surface.mouseY)
                tip.entry = item
                tip.open()
            }
        }
        function hideTip() {
            dwell.stop()
            warm.stop()
            tip.close()
        }

        function readingOrder() {
            const points = view.layout.positions
            return Object.keys(points).sort((a, b) =>
                points[a].y - points[b].y || points[a].x - points[b].x)
        }

        // XP extends a range from the selection mark in visual reading order.
        function selectRange(key, base) {
            if (!mark || !view.layout.positions[mark]) mark = key
            const keys = readingOrder()
            const from = keys.indexOf(mark)
            const to = keys.indexOf(key)
            const range = keys.slice(Math.min(from, to), Math.max(from, to) + 1)
            view.selection = base ? Array.from(new Set(base.concat(range))) : range
        }

        function hit(x, y) {
            let top = null
            for (let i = cells.count - 1; i >= 0; i--) {
                const cell = cells.itemAt(i)
                if (cell && (!top || cell.z > top.z) && cell.intersects(x, y, x, y)) top = cell
            }
            return top?.modelData ?? null
        }

        function updateSelection(x, y) {
            const {control, shift, initial} = gesture
            const left = Math.min(x, origin.x)
            const right = Math.max(x, origin.x)
            const top = Math.min(y, origin.y)
            const bottom = Math.max(y, origin.y)
            const keys = new Set(control || shift ? initial : [])
            for (let i = 0; i < cells.count; i++) {
                const cell = cells.itemAt(i)
                if (!cell?.intersects(left, top, right, bottom)) continue
                const key = cell.modelData.key
                if (control && keys.has(key)) keys.delete(key)
                else keys.add(key)
            }
            view.selection = Array.from(keys)
        }

        function moveIcons(event) {
            const dx = Math.round(event.x - origin.x)
            const dy = Math.round(event.y - origin.y)
            if (!dragging && Math.max(Math.abs(dx), Math.abs(dy)) < Style.space(4)) return
            const target = hit(event.x, event.y)
            const right = event.button === Qt.RightButton || (event.buttons & Qt.RightButton)
            if (!right && view.shelf?.visible && view.chosen.every(item => !!item.path)
                    && view.shelf.desktopDrag(event.x, event.y)) {
                gesture = Object.assign({}, gesture, {phase: "drag", dx, dy, destination: null, action: "copyHere"})
                return
            }
            const preview = Drop.preview(view.chosen, view.selection, target, right, event.modifiers)
            gesture = Object.assign({}, gesture, {phase: "drag", dx, dy}, preview)
        }

        function drop(event) {
            // A menu may outlive the grab. Capture the source and the offset now.
            const {anchor, destination, dx, dy, action} = gesture
            const first = view.chosen.find(item => item.key === anchor)
            if (!first) return
            const group = [first].concat(view.chosen.filter(item => item.key !== anchor))
            const request = {
                anchor, destination, dx, dy,
                keys: group.map(item => item.key),
                paths: group.every(item => !!item.path) ? group.map(item => item.path) : []
            }
            if (view.shelf?.desktopTarget && request.paths.length) view.shelf.receiveFiles(request.paths)
            else if (event.button === Qt.RightButton) view.dropMenu(request, Qt.point(event.x, event.y))
            else view.finishDrop(request, action)
        }

        function reconcile(keys) {
            // A refresh can remove part of a Ctrl range while the button is down.
            gesture.initial = gesture.initial.filter(key => keys.has(key))
            if (!keys.has(gesture.initialFocus)) gesture.initialFocus = ""
            if (!keys.has(gesture.initialMark)) gesture.initialMark = ""
            if (anchor && !keys.has(anchor)) cancel(true)
        }

        function cancel(restore = false) {
            if (dragging) view.shelf?.endDesktopDrag()
            if (restore && selecting) {
                view.selection = gesture.initial
                focusKey = gesture.initialFocus
                mark = gesture.initialMark
            }
            gesture = null
        }

        function navigate(event) {
            if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                const keys = readingOrder()
                selectKey(keys[event.key === Qt.Key_Home ? 0 : keys.length - 1], event.modifiers)
                return
            }
            const points = view.layout.positions
            const start = points[focusKey]
            const horizontal = event.key === Qt.Key_Left || event.key === Qt.Key_Right
            const direction = event.key === Qt.Key_Left || event.key === Qt.Key_Up ? -1 : 1
            let best = ""
            let score = Infinity
            for (const key in points) {
                if (!start) { best = key; break }
                const dx = points[key].x - start.x
                const dy = points[key].y - start.y
                const distance = (horizontal ? dx : dy) * direction
                const offset = Math.abs(horizontal ? dy : dx)
                if (distance <= 0 || distance < offset) continue
                const cost = distance + offset * 2
                if (cost < score) { score = cost; best = key }
            }
            selectKey(best, event.modifiers)
        }

        function reveal(key) {
            const point = view.layout.positions[key]
            if (!point) return
            const x = point.x
            view.scrollX = Math.max(0, Math.min(view.scrollEnd,
                Math.max(x + view.cellWidth - view.width + 2 * view.margin, Math.min(view.scrollX, x))))
        }

        function selectKey(best, modifiers) {
            if (!best || !view.showing) return
            if ((modifiers & Qt.ShiftModifier) && !mark) mark = focusKey
            focusKey = best
            const control = modifiers & Qt.ControlModifier
            if (modifiers & Qt.ShiftModifier) selectRange(best, control ? view.selection : null)
            else if (!control) {
                mark = best
                view.selection = [best]
            }
            reveal(best)
        }

        function openIcon(item) {
            if (!view.acceptsActions || !view.showing) return
            hideTip()
            forceActiveFocus()
            selectKey(item.key, 0)
            view.activate(item)
        }

        function toggleSelection(key) {
            hideTip()
            forceActiveFocus()
            focusKey = mark = key
            view.selection = view.selection.includes(key)
                ? view.selection.filter(value => value !== key) : view.selection.concat(key)
            reveal(key)
        }

        function keyboardMenu() {
            hideTip()
            const item = view.chosen.find(row => row.key === focusKey) ?? view.chosen[0]
            if (!item) {
                view.menu(null, Qt.point(view.margin, view.margin), true)
                return
            }
            reveal(item.key)
            const point = view.layout.positions[item.key]
            view.menu(item, Qt.point(grid.x + point.x + view.cellWidth / 2,
                                     grid.y + point.y + view.iconSize + Style.space(4)), true)
        }

        property string prefix: ""
        Timer { id: typing; interval: 1000; onTriggered: surface.prefix = "" }
        function findName(text) {
            const keys = readingOrder()
            const names = new Map(view.items.map(item => [item.key, item.name.toLowerCase()]))
            const letter = text.toLowerCase()
            const cycle = !prefix || prefix === letter
            const query = cycle ? letter : prefix + letter
            const start = Math.max(0, keys.indexOf(focusKey) + (cycle ? 1 : 0))
            for (let offset = 0; offset < keys.length; offset++) {
                const key = keys[(start + offset) % keys.length]
                if (!names.get(key)?.startsWith(query)) continue
                selectKey(key, 0)
                prefix = query
                typing.restart()
                return
            }
        }

        // The compositor can deliver the next key to the desktop while it
        // transfers focus to the menu opened with Shift+F10.
        Keys.forwardTo: view.overlayKeyTarget ? [view.overlayKeyTarget] : []
        Keys.onPressed: event => {
            if (view.overlayKeyTarget) return
            hideTip()
            const printable = event.text.length > 0 && event.text >= " " && event.text !== "\u007f"
                && !(event.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier))
            if (!printable) prefix = ""
            if (event.key === Qt.Key_Escape && selecting) {
                cancel(true)
            } else if (selecting) return
            else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier)))
                keyboardMenu()
            else if ([Qt.Key_Left, Qt.Key_Up, Qt.Key_Right, Qt.Key_Down, Qt.Key_Home, Qt.Key_End].includes(event.key)) navigate(event)
            else if (printable && view.showing && (event.key !== Qt.Key_Space || prefix)) findName(event.text)
            else if (event.key === Qt.Key_Space && focusKey && view.showing) {
                const control = event.modifiers & Qt.ControlModifier
                const initial = view.selection
                if (event.modifiers & Qt.ShiftModifier) selectRange(focusKey, control ? initial : null)
                else if (control) toggleSelection(focusKey)
                else {
                    mark = focusKey
                    view.selection = [focusKey]
                }
            }
            else if (event.key === Qt.Key_F5) view.command("refresh")
            else if (event.matches(StandardKey.Undo)) view.command("undo")
            else if (event.matches(StandardKey.SelectAll) && view.showing) view.selection = view.items.map(item => item.key)
            else if (event.matches(StandardKey.Copy)) view.command("copy")
            else if (event.matches(StandardKey.Cut)) view.command("cut")
            else if (event.matches(StandardKey.Paste)) view.command("paste")
            else if (event.key === Qt.Key_Delete) view.command("delete")
            else if (event.key === Qt.Key_F2) view.command("rename")
            else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && (event.modifiers & Qt.AltModifier))
                view.command("fileProperties")
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) view.command("open")
            else if (event.key === Qt.Key_Escape) {
                view.selection = []
                view.escapePressed()
            }
            else return
            event.accepted = true
        }
        onPressed: event => {
            hideTip()
            prefix = ""
            forceActiveFocus()
            const item = hit(event.x, event.y)
            if (selecting) {
                cancel(true)
                event.accepted = false
                return
            }
            const control = !!(event.modifiers & Qt.ControlModifier)
            const shift = !!(event.modifiers & Qt.ShiftModifier)
            const initial = view.selection
            const right = event.button === Qt.RightButton
            gesture = {
                phase: right ? "context" : item ? "icon" : "band",
                origin: Qt.point(event.x, event.y), anchor: item?.key ?? "",
                control, shift, initial, initialFocus: focusKey, initialMark: mark
            }
            if (right) {
                if (!item) view.selection = []
                else if (!view.selection.includes(item.key)) view.selection = [item.key]
                focusKey = anchor
                if (!item || !initial.includes(focusKey)) mark = focusKey
                return
            }
            if (item) {
                focusKey = anchor
                // Defer clicks on a selected item until a drag is ruled out.
                if (!shift) mark = anchor
                if (initial.includes(anchor)) return
                view.selection = control && !shift ? initial.concat(anchor) : [anchor]
                return
            }
            if (!control && !shift) {
                view.selection = []
                focusKey = ""
                mark = ""
            }
        }
        onPositionChanged: event => {
            if (rubberBand) updateSelection(event.x, event.y)
            else if (anchor) moveIcons(event)
            else if (!pressed && view.showing) {
                if (tip.visible) {
                    if (hit(event.x, event.y)?.key === tip.entry?.key) return
                    tip.close()
                    warm.restart()
                }
                dwell.interval = warm.running ? 100 : 500
                dwell.restart()
            }
        }
        onExited: hideTip()
        onActiveFocusChanged: if (!activeFocus) {
            prefix = ""
            hideTip()
        }
        onReleased: event => {
            if (!gesture) return
            if (anchor) moveIcons(event)
            const {phase, control, shift, initial} = gesture
            if (phase === "drag") drop(event)
            else if (phase === "context") {
                const target = hit(event.x, event.y)
                if ((target?.key ?? "") === anchor) view.menu(target, Qt.point(event.x, event.y), false)
            } else if (rubberBand && (event.x !== origin.x || event.y !== origin.y)) {
                updateSelection(event.x, event.y)
                if (view.selection.length) {
                    focusKey = view.selection[view.selection.length - 1]
                    if (!shift) mark = focusKey
                }
            } else if (anchor) {
                const target = phase === "activate" ? hit(event.x, event.y) : null
                if (target?.key === anchor) view.activate(target)
                else if (shift) selectRange(anchor, control ? initial : null)
                else if (!control) view.selection = [anchor]
                else if (initial.includes(anchor)) view.selection = initial.filter(key => key !== anchor)
            }
            cancel()
        }
        onCanceled: cancel(true)
        onDoubleClicked: event => {
            // Keep receiving the second press and release. A fast second
            // press can also start a drag immediately after selecting.
            event.accepted = false
            if (gesture?.phase === "icon" && event.button === Qt.LeftButton
                    && hit(event.x, event.y)?.key === anchor && view.selection.includes(anchor)
                    && !(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)))
                gesture = Object.assign({}, gesture, {phase: "activate"})
        }
        function scrollColumns(direction) {
            view.scrollX = Math.max(0, Math.min(view.scrollEnd, view.scrollX + direction * view.cellWidth))
        }
        onWheel: event => {
            const delta = event.angleDelta.y || event.angleDelta.x
            if (selecting || !delta) return
            scrollColumns(delta > 0 ? -1 : 1)
        }
    }

    Rectangle {
        visible: surface.rubberBand && (width > 2 || height > 2)
        x: Math.min(surface.origin.x, surface.mouseX)
        y: Math.min(surface.origin.y, surface.mouseY)
        width: Math.abs(surface.mouseX - surface.origin.x)
        height: Math.abs(surface.mouseY - surface.origin.y)
        color: "#50316ac5"
        border.color: "#316ac5"
        border.width: 1
    }
}
