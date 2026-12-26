pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import "../qml" as Kit
import "../qml/Tokens.js" as K1

Item {
    id: surface
    width: 840
    height: 560
    visible: true

    Kit.Rail { id: rail; height: parent.height }
    Kit.NavigationItem {
        id: section
        text: "网络与共享"
        artwork: Kit.Icons.source("network", 20)
        onClicked: selected = !selected
    }
    Kit.Page { id: page; navigation: rail }
    Kit.PageHeader { id: header; page: page }
    Kit.ActionBar {
        id: footer
        page: page
        height: Math.max(implicitHeight, commands.height + 2 * gap)
        Kit.ActionRow {
            id: commands
            availableWidth: footer.available
            anchors { right: parent.right; rightMargin: footer.margin; verticalCenter: parent.verticalCenter }
            Kit.ActionButton {
                id: secondary
                visible: false
                text: "Copy JSON configuration"
            }
            Kit.ActionButton { id: action; text: "Copy" }
        }
    }
    Kit.CheckRow {
        id: check
        x: page.x + page.inset
        y: header.height
        width: page.width - 2 * page.inset
        text: "Show names"
    }
    Kit.FormRow {
        id: row
        x: check.x
        y: check.y + check.height
        width: check.width
        caption: "搜索文件名或文件夹名称 · Find a file or folder"
        Kit.SearchField {
            id: field
            x: row.fieldX
            y: row.fieldY
            width: row.fieldWidth
            placeholderText: "Search"
            clearLabel: "Clear"
            onClearRequested: clear()
        }
    }
    Kit.IconGrid {
        id: icons
        anchors { left: page.left; right: page.right; top: row.bottom; bottom: footer.top }
        query: field.text
    }
    Column {
        id: choices
        x: page.x
        y: header.height
        visible: false
        Kit.Dropdown {
            id: order
            model: ["Frequent", "Name", "Size"]
        }
        Kit.Slider {
            id: size
            from: 16
            to: 80
            stepSize: K1.tight
            snapMode: Kit.Slider.SnapAlways
        }
        Kit.ToolAction { id: tool; artwork: Kit.Icons.source("pin", 18); text: "Pin"; checkable: true }
    }
    Kit.PaneStrip {
        id: groupStrip
        visible: false
        width: 803
        height: 160
        model: ["files", "home", "star", "gear"]
        minimumPaneWidth: 160
        onPicked: key => current = key
        delegate: Kit.PaneCell {
            id: cell
            strip: groupStrip
            sourceComponent: Kit.MenuEntry {
                text: cell.modelData
                artwork: Kit.Icons.source(cell.modelData, iconWidth)
                checkable: true
            }
        }
    }
    Kit.DesktopTile {
        id: tile
        visible: false
        text: "Broadband Connection"
        artwork: Kit.Icons.source("router", 32)
    }

    Kit.Icon { id: icon; visible: false; name: "folder" }
    Kit.EdgeSlide { id: edge; opened: false }
    Kit.WindowZoom {
        id: zoom
        opened: false
        anchors.centerIn: parent
        sourceBounds: Qt.rect(12, 496, 96, 32)
        sourceComponent: Kit.DialogFrame {
            width: 440
            height: 252
            workHeight: surface.height - K1.section
            text: "K1"
            closeLabel: "Close"
            onDismiss: zoom.opened = false
        }
    }

    SignalSpy { id: clicks; target: action; signalName: "clicked" }
    SignalSpy { id: requests; target: check; signalName: "picked" }
    SignalSpy { id: previews; target: icons; signalName: "preview" }
    TestCase {
        name: "K1"
        when: windowShown

        function cleanup() {
            Kit.Theme.reduceMotion = true
            zoom.opened = false
            edge.opened = false
            zoom.suspended = false
            zoom.minimized = false
            Kit.Theme.reduceMotion = false
            Kit.Theme.scale = 1
            field.clear()
            action.enabled = true
            secondary.visible = false
            order.popup.close()
            choices.visible = false
            groupStrip.visible = false
            surface.width = 840
        }

        function test_gridAndFooter() {
            for (const scale of [1, 1.25, 1.5]) {
                Kit.Theme.scale = scale
                for (const width of [840, 604, 480]) {
                    surface.width = width
                    tryCompare(page, "x", rail.width)
                    compare(footer.x, rail.width)
                    compare(footer.width, width - rail.width)
                    compare(header.width, footer.width)
                    compare(field.x + field.width, row.width - row.inset)
                    verify(field.y + field.height <= row.height)
                    verify(footer.margin === page.inset)
                    verify(commands.x + commands.width <= footer.width - footer.margin)
                    verify(row.stacked === (row.width < Kit.Theme.space(344)))
                }
            }
        }

        function test_actionRow() {
            secondary.visible = true
            action.forceActiveFocus(Qt.TabFocusReason)
            tryCompare(action, "x", secondary.width + footer.gap)
            surface.width = rail.width + 288
            tryVerify(() => commands.stacked && action.y === secondary.height + footer.gap)
            compare(action.width, footer.available)
            compare(secondary.width, action.width)
            compare(secondary.x + secondary.width, action.x + action.width)
            verify(commands.x >= footer.margin)
            compare(footer.height, action.height + secondary.height + 3 * footer.gap)
            verify(action.activeFocus)
            secondary.visible = false
            tryCompare(commands, "stacked", false)
            tryCompare(footer, "height", footer.implicitHeight)
            verify(action.activeFocus)
        }

        function test_optionsAndSlider() {
            choices.visible = true
            order.currentIndex = 0
            mouseClick(order)
            tryCompare(order.popup, "visible", true)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            tryCompare(order.popup, "visible", false)
            compare(order.currentText, "Name")
            order.popup.open()
            tryCompare(order.popup, "visible", true)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Escape)
            tryCompare(order.popup, "visible", false)
            compare(order.currentText, "Name")
            size.forceActiveFocus(Qt.TabFocusReason)
            size.value = 32
            keyClick(Qt.Key_Right)
            compare(size.value, 36)
            mouseClick(size, 1, size.height / 2)
            compare(size.value, size.from)
            mouseClick(size, size.width - 1, size.height / 2)
            compare(size.value, size.to)
            tool.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            verify(tool.checked)
        }

        function test_panesPreserveContent() {
            groupStrip.visible = true
            tryCompare(groupStrip, "count", 4)
            let right = 0
            for (let i = 0; i < groupStrip.count; ++i) {
                const cell = groupStrip.itemAt(i)
                compare(cell.x, right)
                right += cell.width
                compare(groupStrip.keyAt(groupStrip, cell.x + 1, 80), cell.modelData)
                verify(cell.item.origin.width > 0)
                compare(cell.item.text, groupStrip.model[i])
            }
            compare(right, groupStrip.width)
            const entry = groupStrip.itemAt(2).item
            mouseClick(entry)
            verify(entry.checked)
            groupStrip.width = 360
            tryCompare(groupStrip, "compact", true)
            tryVerify(() => groupStrip.keyAt(groupStrip, 210, 8) === "star")
            mouseClick(groupStrip, 210, 8)
            tryCompare(groupStrip, "current", "star")
            verify(entry.visible)
            compare(groupStrip.keyAt(groupStrip, 190, 80), "star")
            compare(groupStrip.itemAt(2).width, groupStrip.width)
            groupStrip.width = 803
            verify(!groupStrip.compact)
            compare(groupStrip.itemAt(2).item, entry)
            verify(entry.checked)
        }

        function test_activation() {
            clicks.clear()
            action.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            compare(clicks.count, 1)
            mouseClick(action)
            compare(clicks.count, 2)
            action.enabled = false
            mouseClick(action)
            compare(clicks.count, 2)
            field.forceActiveFocus()
            mouseMove(section)
            verify(field.activeFocus)
            mouseClick(section)
            verify(section.selected)
            requests.clear()
            mouseClick(check)
            compare(requests.count, 1)
            compare(requests.signalArguments[0][0], true)
            verify(!check.checked)
        }

        function test_desktopTile() {
            for (const scale of [1, 1.25, 1.5]) {
                Kit.Theme.scale = scale
                tryVerify(() => !tile.truncated)
                compare(tile.origin.width, Kit.Theme.space(K1.section))
                const center = tile.origin.x + tile.origin.width / 2
                fuzzyCompare(center, tile.width / 2, 0.5)
                compare(tile.caption.y - tile.origin.y - tile.origin.height, Kit.Theme.space(K1.tight))
                verify(tile.caption.y + tile.caption.height <= tile.height)
            }
            Kit.Theme.scale = 1
            tile.text = "A very long name with a file extension.txt"
            tile.expanded = true
            verify(tile.needsExpansion)
            tile.expansion = {width: 188, height: 200, x: -46}
            tryVerify(() => !tile.truncated)
            tile.expansion = null
            tile.expanded = false
            tile.text = "Broadband Connection"
        }

        function test_iconBrowser() {
            previews.clear()
            tryCompare(icons, "count", Kit.Icons.names.length)
            verify(!!icons.currentName)
            field.forceActiveFocus()
            keyClick(Qt.Key_F)
            keyClick(Qt.Key_O)
            keyClick(Qt.Key_L)
            tryVerify(() => icons.count > 0 && icons.count < Kit.Icons.names.length)
            icons.forceActiveFocus()
            keyClick(Qt.Key_Return)
            compare(previews.count, 1)
            compare(previews.signalArguments[0][0], icons.currentName)
            compare(previews.signalArguments[0][1].width, icons.iconSize)
            mouseClick(field, field.width - 12, field.height / 2)
            tryCompare(icons, "count", Kit.Icons.names.length)
        }

        function test_iconsAndFonts() {
            for (const font of [Kit.Theme.sans, Kit.Theme.mono, Kit.Theme.serif]) {
                tryCompare(font, "status", FontLoader.Ready)
                verify(!!font.name)
            }
            verify(Kit.Icons.names.length >= 132)
            compare(new Set(Kit.Icons.names).size, Kit.Icons.names.length)
            for (const size of [16, 64]) {
                const shapes = new Map()
                icon.size = size
                for (const name of Kit.Icons.names) {
                    icon.name = name
                    tryCompare(icon, "status", Image.Ready)
                    compare(icon.width, size)
                    const shape = String(icon.source)
                    verify(!shapes.has(shape), name + " duplicates " + shapes.get(shape) + " at " + size)
                    shapes.set(shape, name)
                }
            }
        }

        function test_slide() {
            edge.opened = true
            compare(edge.duration, K1.slideInMs)
            tryVerify(() => edge.progress > 0)
            const fraction = edge.progress
            edge.opened = false
            compare(edge.progress, fraction)
            verify(edge.duration <= K1.slideOutMs)
            Kit.Theme.reduceMotion = true
            compare(edge.progress, 0)
            verify(!edge.running)
            edge.opened = true
            compare(edge.progress, 1)
        }

        function test_minimizeDraggedWindow() {
            zoom.minimized = true
            zoom.opened = true
            tryCompare(zoom, "fraction", 1)
            zoom.item.offset = Qt.point(30, -24)
            const atRest = zoom.item.mapToItem(surface, 0, 0, zoom.width, zoom.height)
            zoom.opened = false
            tryVerify(() => zoom.fraction > 0 && zoom.fraction < 1)
            const f = zoom.fraction
            const point = zoom.item.mapToItem(surface, zoom.width / 2, zoom.height / 2)
            const anchor = zoom.sourceBounds
            fuzzyCompare(point.x, (anchor.x + anchor.width / 2) * (1 - f) + (atRest.x + atRest.width / 2) * f, 0.01)
            fuzzyCompare(point.y, (anchor.y + anchor.height / 2) * (1 - f) + (atRest.y + atRest.height / 2) * f, 0.01)
            zoom.opened = true
            compare(zoom.item.mapToItem(surface, zoom.width / 2, zoom.height / 2), point)
            tryCompare(zoom, "fraction", 1)
            compare(zoom.item.mapToItem(surface, 0, 0, zoom.width, zoom.height), atRest)
        }

        function test_realSourceAndReversal() {
            zoom.opened = true
            verify(zoom.item)
            compare(zoom.fraction, 0)
            const origin = zoom.sourceBounds
            const start = zoom.item.mapToItem(surface, 0, 0, zoom.width, zoom.height)
            fuzzyCompare(start.x + start.width / 2, origin.x + origin.width / 2, 0.01)
            fuzzyCompare(start.y + start.height / 2, origin.y + origin.height / 2, 0.01)
            fuzzyCompare(start.height, origin.height, 0.01)
            tryVerify(() => zoom.fraction > 0)
            const pose = zoom.item.mapToItem(surface, 0, 0, zoom.width, zoom.height)
            fuzzyCompare(pose.width / pose.height, zoom.width / zoom.height, 0.001)
            zoom.opened = false
            verify(zoom.active)
            compare(zoom.item.mapToItem(surface, 0, 0, zoom.width, zoom.height), pose)
            zoom.opened = true
            compare(zoom.item.mapToItem(surface, 0, 0, zoom.width, zoom.height), pose)
            tryCompare(zoom, "fraction", 1)
            zoom.item.offset = Qt.point(12, -20)
            zoom.opened = false
            zoom.suspended = true
            compare(zoom.fraction, 0)
            verify(!zoom.active && !zoom.item)
        }
    }
}
