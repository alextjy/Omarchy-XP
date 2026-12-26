pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons
import "TaskModel.js" as TaskModel
import "../k1/qml/Tokens.js" as K1

Item {
    id: tasks

    required property var strings
    required property bool previewsEnabled
    required property Tasks primaryTasks
    property int languageWidth: 0
    required property var appLibrary
    signal contextRequested()
    signal launchRequested(var entry)
    property int contentX: 0
    property var gesture: null
    readonly property var pressSlot: gesture?.press ?? null
    readonly property bool dragging: gesture?.phase === "dragging"
    readonly property var output: QsWindow.window?.screen ?? null
    readonly property var monitor: output ? Hyprland.monitorFor(output) : null
    readonly property int activeWorkspace: monitor?.activeWorkspace?.id ?? -1

    function entryFor(window) {
        const id = window?.appId || ""
        if (!id) return null
        return DesktopEntries.byId(id)
            || DesktopEntries.applications.values.find(app => app.startupClass === id && !app.noDisplay)
            || DesktopEntries.heuristicLookup(id)
    }

    function iconId(window) {
        const id = window?.appId ?? ""
        if (id === "org.quickshell") {
            if (window.title === strings.t("themeSettings")) return "luna-settings"
            if (window.title === strings.t("resource.viewer")) return "luna-resources"
        }
        return id
    }

    function buttonImage(pressed, active, hot, flashing = false) {
        if (pressed) return "../k1/controls/task-active.png"
        if (flashing) return "../k1/controls/task-flash.png"
        if (active) return hot ? "../k1/controls/task-active-hot.png" : "../k1/controls/task-active.png"
        return hot ? "../k1/controls/task-hot.png" : "../k1/controls/task-normal.png"
    }

    // Freeze the slots only while a numbered workspace can be dragged.
    readonly property var pressedOrder: pressSlot?.order ?? null
    readonly property var ordered: pressedOrder ?? liveOrder
    // All outputs use the same registry. Keep drag state and geometry local.
    readonly property var localOrder: primaryTasks === tasks
        ? TaskModel.ordered(ToplevelManager.toplevels.values, Hyprland.toplevels.values) : []
    readonly property var liveOrder: primaryTasks?.localOrder ?? []

    // Painting, hit testing and whole-window motion share the same button slots.
    // Leave room for multi-digit workspace buttons even in icon-only mode.
    readonly property var groups: {
        const result = []
        for (let i = 0; i < ordered.length; ++i) {
            const id = ordered[i].workspace
            const previous = result[result.length - 1]
            if (previous?.id === id) {
                previous.count++
                continue
            }
            const label = TaskModel.numbered(id) ? String(id) : "·"
            const column = Style.space(13 + 8 * label.length)
            result.push({ id, label, column, first: i, count: 1 })
        }
        return result
    }
    readonly property int padding: Style.space(K1.gap)
    readonly property int buttonTop: Style.space(3)
    readonly property int buttonHeight: height - buttonTop - Style.space(2)
    readonly property int overhead: groups.reduce((sum, group) => sum + group.column + padding, 0)
    readonly property int buttonWidth: Math.max(Style.space(34),
        Math.min(Style.space(164), Math.floor((width - overhead) / Math.max(1, ordered.length))))
    readonly property var positions: {
        let left = 0
        return groups.map((group, index) => {
            const span = group.column + group.count * buttonWidth + padding
            const item = Object.assign({index, left, span}, group)
            left += span
            return item
        })
    }
    readonly property var pressedGroup: pressSlot?.order ? positions[pressSlot.groupIndex] : null
    readonly property var lastNumberedGroup: positions.filter(group => TaskModel.numbered(group.id)).pop()
    readonly property int contentWidth: overhead + ordered.length * buttonWidth
    readonly property bool overflow: contentWidth > width
    readonly property int available: Math.max(0, width - (overflow ? Style.space(18) : 0))
    // Each stop begins with a workspace number and a complete task. Stop
    // scrolling as soon as the final task fits, ignoring trailing padding.
    readonly property var scrollStops: {
        if (!overflow) return [0]
        const stops = []
        for (const group of positions) {
            for (let n = 0; n < group.count; ++n) {
                const offset = group.left + n * buttonWidth
                stops.push(offset)
                if (offset + available >= contentWidth - padding) return stops
            }
        }
        return stops
    }
    readonly property int scrollEnd: scrollStops[scrollStops.length - 1] ?? 0
    clip: true
    onScrollStopsChanged: scroll(0)

    function groupOffset(group) {
        if (!dragging || !pressedGroup) return 0
        const from = pressedGroup.id
        const {to, offset} = gesture
        if (group.id === from) return offset
        if (group.id > from && group.id <= to) return -pressedGroup.span
        if (group.id < from && group.id >= to) return pressedGroup.span
        return 0
    }

    function hit(x, duringDrag = false) {
        const group = positions.find(row => x >= row.left && x < row.left + row.span)
        if (!group || (!duringDrag && x >= group.left + group.span - padding)) return null
        const button = Math.floor((x - group.left - group.column) / buttonWidth)
        const number = x < Math.max(group.left, contentX) + group.column
        const index = number ? group.first : group.first + Math.max(0, Math.min(group.count - 1, button))
        if (!duringDrag && !(number ? numbers.itemAt(group.index) : buttons.itemAt(index))?.visible) return null
        return {group, index, number}
    }

    function buttonFits(left, group) {
        return left >= group.column && left + buttonWidth <= available
    }

    // Report the actual, clipped slot on each output, including changes
    // caused by scrolling, tray expansion, and reloading the compositor.
    readonly property string slots: {
        if (!output || available < 1 || height < 1 || !/^[A-Za-z0-9_.:-]+$/.test(output.name)) return ""
        const entries = []
        const ranges = []
        for (const group of positions) {
            const first = Math.max(0, group.left - contentX)
            let end = first
            for (let n = 0; n < group.count; ++n) {
                const item = ordered[group.first + n]
                const left = group.left + group.column + n * buttonWidth - contentX
                const visible = buttonFits(left, group)
                if (visible) end = left + buttonWidth
                const address = TaskModel.addressOf(item?.client)
                if (!address) continue
                // Off-screen windows still need a destination for minimize
                // animations, but a one-pixel endpoint cannot take gestures.
                const begin = Math.max(0, Math.min(available - 1, left))
                entries.push('["' + address + '"]={' + Math.round(parent.x + begin) + ',' + (visible ? buttonWidth : 1) + '}')
            }
            if (end > first) ranges.push(first, end)
        }
        return '"' + output.name + '",' + Math.round(height) + ',{' + entries.join(",") + '},'
            + [Math.round(parent.x), available, contentWidth, Math.round(parent.x + available),
               Math.round(width - available) + languageWidth].join(",") + ',{' + ranges.join(",") + '},'
            + buttonTop + ',' + buttonHeight
    }
    onSlotsChanged: if (!publish.running) publish.start()
    // The frame stores global rectangles. Moving an output can leave all
    // button offsets and the serialized table unchanged.
    Connections {
        target: tasks.output
        function onGeometryChanged() { publish.restart() }
    }
    Timer {
        id: publish
        interval: 16
        onTriggered: {
            if (tasks.slots && !tasks.pressedOrder)
                Hyprland.dispatch('function() if hl.plugin.luna and hl.plugin.luna.taskbar then hl.plugin.luna.taskbar(' + tasks.slots + ') end end')
        }
    }
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "configreloaded") publish.restart()
            if (tasks.primaryTasks === tasks && (event.name === "movewindowv2" || event.name === "changeworkspaceid"))
                settle.restart()
            if (event.name !== "custom" || !event.data.startsWith("luna-launch,")) return
            const [, output, address] = event.data.split(",")
            if (tasks.output?.name !== output || !/^[a-f0-9]+$/i.test(address)) return
            const index = tasks.ordered.findIndex(item => TaskModel.addressOf(item.client) === address)
            if (index >= 0) tasks.launchRequested(buttons.itemAt(index)?.entry)
        }
    }

    function finishPress(commit) {
        const span = commit && dragging ? TaskModel.reorderSpan(positions, pressedGroup?.id, gesture.to) : []
        gesture = null
        publish.restart()
        if (!span.length) return
        // One callback per drop. Only numeric IDs from the compositor are
        // embedded in the dispatch, never titles, app IDs or workspace names.
        Hyprland.dispatch('function() local reorder = dofile(os.getenv("HOME") .. '
            + '"/.config/omarchy/plugins/alextjy.luna/workspaces.lua") reorder({' + span.join(",") + '}) end')
        primaryTasks?.requestRefresh()
    }

    // All outputs use the same Hyprland models. Coalesce local actions
    // with movewindowv2 and standalone changeworkspaceid events.
    function requestRefresh() { settle.restart() }
    onPrimaryTasksChanged: {
        if (!settle.running || primaryTasks === tasks) return
        settle.stop()
        primaryTasks?.requestRefresh()
    }

    Timer {
        id: settle
        interval: 40
        onTriggered: {
            Hyprland.refreshWorkspaces()
            Hyprland.refreshToplevels()
            Hyprland.refreshMonitors()
        }
    }

    function scroll(distance) {
        const goal = Math.max(0, Math.min(scrollEnd, contentX + distance))
        const index = scrollStops.findIndex(offset => offset >= goal)
        if (index < 0) return
        contentX = distance < 0 && scrollStops[index] > goal ? scrollStops[index - 1] : scrollStops[index]
    }

    // Dispatch the complete focus change in one Lua callback. Restore the
    // user's pointer policy before Hyprland handles another input event.
    function dispatchAtPointer(commands, taskHex = "", minimizeCommands = []) {
        const dispatch = list => list.map(cmd => "hl.dispatch(" + cmd + ")").join("\n")
        // A Wayland activation event may still be in flight when the next
        // click arrives. Verify the live focus before moving any window.
        const actions = taskHex ? `
            local active = hl.get_active_window()
            local target = hl.get_window("address:0x${taskHex}")
            if not target then return end
            if ${minimizeCommands.length > 0} and active and active.address == target.address then
                ${dispatch(minimizeCommands)}
            else
                if hl.plugin.luna and hl.plugin.luna.prepareTaskFocus then
                    hl.plugin.luna.prepareTaskFocus("${taskHex}")
                end
                ${dispatch(commands)}
            end` : dispatch(commands)
        Hyprland.dispatch(`function()
            local cursor = {
                no_warps = hl.get_config("cursor.no_warps"),
                warp_on_change_workspace = hl.get_config("cursor.warp_on_change_workspace"),
                warp_on_monitor_change = hl.get_config("cursor.warp_on_monitor_change")
            }
            hl.config({cursor = {no_warps = true, warp_on_change_workspace = 0, warp_on_monitor_change = 0}})
            local ok, err = pcall(function()
                ${actions}
            end)
            hl.config({cursor = cursor})
            if not ok then error(err) end
        end`.replace(/\n/g, " "))
    }

    function activate(key, number) {
        if (!visible || !enabled || pressSlot) return
        const item = liveOrder.find(row => row.key === key)
        if (!item?.window) return
        if (number && TaskModel.numbered(item.workspace))
            dispatchAtPointer(['hl.dsp.focus({ workspace = "' + item.workspace + '" })'])
        else switchTo(item, true)
    }

    function switchTo(item, toggle = false) {
        const window = item.window
        if (!item.client) {
            if (toggle && window.activated) window.minimized = true
            else window.activate()
            return
        }
        const hex = TaskModel.addressOf(item.client)
        if (!hex) return
        const address = "0x" + hex
        const target = 'window = "address:' + address + '"'
        const commands = []
        const minimize = []
        // Omarchy's minimize command stops early when its Dock is off.
        // Keep its workspace and tag format so either UI can restore the window.
        if (toggle && window.activated && !item.minimized) {
            const workspace = item.client.workspace?.id
            if (!(workspace > 0)) return
            for (const tag of TaskModel.restoreTags(item.client))
                minimize.push('hl.dsp.window.tag({ tag = "-' + tag + '", ' + target + ' })')
            minimize.push('hl.dsp.window.tag({ tag = "+omarchy-minimized-from-' + workspace + '", ' + target + ' })')
            minimize.push('hl.dsp.window.move({ workspace = "special:minimized", follow = false, ' + target + ' })')
            minimize.push('hl.dsp.focus({ workspace = "' + workspace + '" })')
        }
        if (item.minimized) {
            const workspace = TaskModel.numbered(item.workspace)
                ? item.workspace : Hyprland.focusedMonitor?.activeWorkspace?.id
            if (!(workspace > 0)) return
            commands.push('hl.dsp.window.move({ workspace = "' + workspace + '", ' + target + ' })')
            commands.push('hl.dsp.window.tag({ tag = "-omarchy-minimized-from-' + workspace + '", ' + target + ' })')
        }
        commands.push('hl.dsp.focus({ ' + target + ' })')
        commands.push('hl.dsp.window.alter_zorder({ mode = "top", ' + target + ' })')
        dispatchAtPointer(commands, hex, minimize)
        if (minimize.length || item.minimized) primaryTasks?.requestRefresh()
    }

    Repeater {
        id: numbers
        model: tasks.positions.length
        delegate: BorderImage {
            id: numberButton
            required property int index
            readonly property var group: tasks.positions[index]
            readonly property bool active: group?.id === tasks.activeWorkspace
            readonly property bool hot: pointer.containsMouse && !!pointer.hovered?.number
                && pointer.hovered.group.id === group?.id
            readonly property real origin: group ? group.left - tasks.contentX + tasks.groupOffset(group) : 0
            visible: !!group && (tasks.dragging || (origin + group.span - tasks.padding > 0
                && x + group.column + tasks.buttonWidth <= tasks.available))
            Accessible.role: Accessible.Button
            Accessible.ignored: !visible || !TaskModel.numbered(group?.id)
            Accessible.name: tasks.strings.t("exposeWorkspace").arg(group?.label ?? "")
            Accessible.selectable: true
            Accessible.selected: active
            Accessible.onPressAction: if (visible && TaskModel.numbered(group?.id))
                tasks.activate(tasks.ordered[group.first]?.key, true)
            // Keep the workspace button visible when the group scrolls left.
            x: Math.max(0, origin)
            y: tasks.buttonTop
            width: group?.column ?? 0
            height: tasks.buttonHeight
            z: tasks.dragging && index === tasks.pressedGroup?.index ? 4 : 1.5
            border { left: 5; right: 5; top: 5; bottom: 5 }
            source: tasks.buttonImage(pointer.pressed && tasks.pressSlot?.number
                && tasks.pressSlot.index === group?.first, active, hot)
            Text {
                anchors.centerIn: parent
                Accessible.ignored: true
                text: numberButton.group?.label ?? ""
                textFormat: Text.PlainText
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                font.bold: true
                color: numberButton.active ? K1.hot : K1.paper
                style: Text.Raised
                styleColor: K1.titleShade
            }
        }
    }

    Repeater {
        id: buttons
        model: tasks.ordered.length
        delegate: BorderImage {
            id: task
            readonly property var modelData: tasks.ordered[index]
            required property int index
            readonly property var window: modelData?.window
            readonly property bool current: !!window?.activated
            visible: !!group && (tasks.dragging || tasks.buttonFits(x, group))
            readonly property var entry: tasks.entryFor(window)
            readonly property bool compact: width < Style.space(64)
            readonly property bool lifted: tasks.dragging && modelData?.workspace === tasks.pressedGroup?.id
            readonly property var group: tasks.positions.find(group => group.id === modelData?.workspace)
            readonly property bool urgent: !!modelData?.client?.urgent && !current
            Accessible.role: Accessible.Button
            Accessible.ignored: !visible || !window
            Accessible.name: caption.text
            Accessible.description: TaskModel.numbered(group?.id) ? tasks.strings.t("exposeWorkspace").arg(group.label) : ""
            Accessible.selectable: true
            Accessible.selected: current
            Accessible.onPressAction: if (visible && window) tasks.activate(modelData.key, false)
            property bool flash: false
            onUrgentChanged: {
                flash = urgent
                if (urgent && !Style.reduceMotion) attention.restart()
                else attention.stop()
            }
            Timer {
                id: attention
                property int remaining: 0
                interval: 500
                repeat: true
                onRunningChanged: if (running) remaining = 4
                onTriggered: {
                    task.flash = !task.flash
                    if (--remaining <= 0) stop()
                }
            }
            readonly property bool hot: lifted || (!tasks.dragging && pointer.containsMouse && pointer.hoverIndex === index)
            readonly property int slotLeft: group ? group.left + group.column + (index - group.first) * width : 0
            x: group ? slotLeft - tasks.contentX + tasks.groupOffset(group) : 0
            y: tasks.buttonTop
            z: lifted ? 3 : 1
            width: tasks.buttonWidth
            height: tasks.buttonHeight
            border { left: 17; right: 5; top: 5; bottom: 5 }
            source: tasks.buttonImage(pointer.pressed && tasks.pressSlot?.index === index
                && !tasks.pressSlot.number, current, hot, urgent && flash)

            function reveal() {
                if (!current || tasks.pressedOrder) return
                if (group && group.span <= tasks.available && group.left < tasks.contentX)
                    tasks.scroll(group.left - tasks.contentX)
                else if (group && x < group.column) tasks.scroll(x - group.column)
                else if (x + width > tasks.available)
                    tasks.scroll(x + width - tasks.available)
            }
            onCurrentChanged: if (current) Qt.callLater(reveal)
            // IPC refreshes replace group objects even when the layout is
            // unchanged. Keep a manually paged view on its current page.
            onSlotLeftChanged: if (current) Qt.callLater(reveal)
            onWidthChanged: if (current) Qt.callLater(reveal)
            Connections {
                target: tasks
                function onAvailableChanged() { if (task.current) Qt.callLater(task.reveal) }
            }
            Component.onCompleted: if (current) Qt.callLater(reveal)

            AppIcon {
                id: icon
                appLibrary: tasks.appLibrary
                x: task.compact ? (parent.width - width) / 2 : Style.space(8)
                anchors.verticalCenter: parent.verticalCenter
                width: Style.space(16)
                entry: task.entry
                appId: tasks.iconId(task.window)
            }

            Text {
                id: caption
                Accessible.ignored: true
                visible: !task.compact
                anchors.left: icon.right
                anchors.leftMargin: Style.space(K1.tight)
                anchors.right: parent.right
                anchors.rightMargin: Style.space(K1.gap)
                anchors.verticalCenter: parent.verticalCenter
                text: task.window?.title || task.entry?.name || task.window?.appId || ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: K1.paper
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                font.bold: task.current
                style: Text.Raised
                styleColor: K1.titleShade
            }
        }
    }

    // The preview never takes focus or intercepts clicks on the taskbar.
    PanelWindow {
        id: preview
        readonly property var slot: tasks.previewsEnabled && tasks.visible && pointer.containsMouse
            && !pointer.pressed ? pointer.hovered : null
        readonly property var button: {
            if (!slot) return null
            if (!slot.number) return buttons.itemAt(slot.index)
            if (!TaskModel.numbered(slot.group.id)) return null
            return numbers.itemAt(slot.group.index)
        }
        readonly property var target: button?.visible ? (slot.number ? slot.group.id : button.window) : null
        readonly property var windows: {
            if (!visible || !slot) return []
            if (!slot.number) return [tasks.ordered[slot.index]]
            // A scrolled group can have buttons outside the visible taskbar.
            const group = slot.group
            return tasks.ordered.slice(group.first, group.first + group.count)
        }
        property var showing: null
        onTargetChanged: {
            hoverDelay.stop()
            if (target && !showing) hoverDelay.start()
            else showing = target
        }
        Timer { id: hoverDelay; interval: 350; onTriggered: preview.showing = preview.target }

        screen: tasks.output
        visible: !!showing && showing === target
        color: "transparent"
        anchors { left: true; bottom: true }
        exclusionMode: ExclusionMode.Ignore
        mask: Region {}
        WlrLayershell.namespace: "luna-task-preview"
        WlrLayershell.layer: WlrLayer.Overlay
        margins.bottom: tasks.height + Style.space(3)
        margins.left: {
            if (!button || !screen) return 0
            const center = tasks.parent.x + button.x + button.width / 2
            return Math.max(0, Math.round(Math.min(center - implicitWidth / 2, screen.width - implicitWidth)))
        }
        implicitWidth: cards.implicitWidth
        implicitHeight: cards.implicitHeight
        Rectangle {
            anchors.fill: cards
            visible: preview.windows.length > 1
            radius: Style.space(8)
            color: Qt.alpha(K1.deepBlue, 0.9)
            border.color: K1.railBorder
        }
        Grid {
            id: cards
            readonly property int screenWidth: preview.screen?.width ?? 312
            readonly property int screenHeight: preview.screen?.height ?? 800
            // Balance the grid for the output's aspect ratio, then fit each card.
            readonly property int rowCount: Math.max(1, Math.round(Math.sqrt(preview.windows.length * screenHeight / screenWidth)))
            columns: Math.max(1, Math.ceil(preview.windows.length / rowCount))
            spacing: Style.space(K1.gap)
            padding: preview.windows.length > 1 ? spacing : 0
            horizontalItemAlignment: Grid.AlignHCenter
            verticalItemAlignment: Grid.AlignVCenter
            readonly property int cardWidth: Math.min(Style.space(312),
                Math.floor((screenWidth - 2 * padding - (columns - 1) * spacing) / columns))
            readonly property int cardHeight: Math.min(Style.space(224), screenHeight * 0.45,
                Math.floor((screenHeight - preview.margins.bottom - 2 * padding - (rowCount - 1) * spacing) / rowCount))

            Repeater {
                model: preview.windows.length
                delegate: WindowPreview {
                    required property int index
                    task: preview.windows[index]
                    entry: tasks.entryFor(window)
                    iconId: tasks.iconId(window)
                    appLibrary: tasks.appLibrary
                    limitWidth: cards.cardWidth
                    limitHeight: cards.cardHeight
                }
            }
        }
    }

    // A single stationary grab survives both model refreshes and the
    // animation of neighbouring buttons out from under the pointer.
    MouseArea {
        id: pointer
        width: Math.min(tasks.contentWidth, tasks.available)
        height: tasks.height
        z: 5
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: tasks.dragging ? Qt.ClosedHandCursor : Qt.ArrowCursor
        readonly property var hovered: tasks.hit(tasks.contentX + mouseX)
        readonly property int hoverIndex: containsMouse && hovered && !hovered.number ? hovered.index : -1

        function updateDrag(x) {
            const press = tasks.pressSlot
            if (!press?.order) return
            if (!tasks.dragging && Math.abs(x - press.pressX) < Style.space(4)) return
            const first = tasks.pressedGroup
            const last = tasks.lastNumberedGroup
            if (!first || !last) return
            const right = last.left + last.span
            const cursor = tasks.contentX + x
            const offset = Math.max(-first.left, Math.min(right - first.left - first.span, cursor - press.startX))
            const target = tasks.hit(Math.max(0, Math.min(right - 1, cursor)), true)
            tasks.gesture = {phase: "dragging", press, to: target?.group.id ?? first.id, offset}
        }

        Timer {
            interval: 32
            repeat: true
            running: tasks.dragging && tasks.overflow && (pointer.mouseX < 12
                ? tasks.contentX > 0 : pointer.mouseX > pointer.width - 12 && tasks.contentX < tasks.scrollEnd)
            onTriggered: {
                tasks.scroll(pointer.mouseX < 12 ? -8 : 8)
                pointer.updateDrag(pointer.mouseX)
            }
        }

        onPressed: event => {
            // A second button cannot take over an existing grab.
            if (tasks.gesture) return
            const startX = tasks.contentX + event.x
            const slot = tasks.hit(startX)
            const item = slot && tasks.ordered[slot.index]
            if (!item) return
            const canDrag = event.button === Qt.LeftButton && TaskModel.numbered(item.workspace)
            const press = {
                index: slot.index, groupIndex: slot.group.index, number: slot.number, key: item.key,
                button: event.button, pressX: event.x, startX, order: canDrag ? tasks.ordered : null
            }
            tasks.gesture = {phase: "pressed", press}
        }
        onPositionChanged: event => updateDrag(event.x)
        onReleased: event => {
            const press = tasks.pressSlot
            if (!press || event.button !== press.button) return
            updateDrag(event.x)
            const slot = tasks.hit(tasks.contentX + event.x)
            const clicked = !tasks.dragging && slot && slot.number === press.number
                && tasks.ordered[slot.index]?.key === press.key
            tasks.finishPress(event.y >= 0 && event.y < height)
            if (!clicked || !containsMouse) return
            if (event.button === Qt.RightButton) {
                const item = tasks.liveOrder.find(row => row.key === press.key)
                const address = TaskModel.addressOf(item?.client)
                if (press.number || !address) return
                tasks.contextRequested()
                Hyprland.dispatch('function() if hl.plugin.luna and hl.plugin.luna.taskMenu then hl.plugin.luna.taskMenu("' + address + '") end end')
            } else tasks.activate(press.key, press.number)
        }
        onCanceled: tasks.finishPress(false)
        onWheel: event => {
            const delta = event.angleDelta.y || event.angleDelta.x
            if (delta && !pressed) tasks.scroll(delta > 0 ? -tasks.buttonWidth : tasks.buttonWidth)
        }
    }

    // XP uses two stacked task-band arrows when another row is needed.
    // The drawer still responds to the wheel and edge dragging.
    Item {
        visible: tasks.overflow
        anchors.right: parent.right
        width: Style.space(18)
        height: parent.height
        z: 6
        Image { anchors.fill: parent; source: "../k1/controls/bar.png" }
        Repeater {
            model: 2
            delegate: Image {
                id: arrow
                required property int index
                width: Style.space(17)
                height: Math.floor((parent.height - 2) / 2)
                y: 1 + index * height
                source: "../k1/controls/task-scroll.png"
                enabled: index === 0 ? tasks.contentX > 0 : tasks.contentX < tasks.scrollEnd
                sourceClipRect: Qt.rect(0, (4 * index + (!enabled ? 3 : press.pressed ? 2 : press.containsMouse ? 1 : 0)) * 17, 17, 17)
                smooth: false
                Accessible.role: Accessible.Button
                Accessible.name: tasks.strings.t(index === 0 ? "previous" : "next")
                Accessible.onPressAction: if (visible && enabled && !tasks.pressSlot) page()
                function page() {
                    const page = Math.max(tasks.buttonWidth, tasks.available - tasks.buttonWidth - Style.space(29))
                    tasks.scroll(index === 0 ? -page : page)
                }
                MouseArea {
                    id: press
                    anchors.fill: parent
                    hoverEnabled: true
                    onPressed: arrow.page()
                }
                Timer {
                    interval: 400
                    repeat: true
                    running: press.pressed && press.containsMouse && arrow.enabled
                    onTriggered: arrow.page()
                }
            }
        }
    }
}
