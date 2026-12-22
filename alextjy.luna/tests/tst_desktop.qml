import QtTest
import "../DesktopLayout.js" as Layout
import "../ApplicationSearch.js" as Applications

TestCase {
    name: "DesktopLayout"

    function icons(count) {
        return Array.from({length: count}, (_, index) => ({key: "item" + index}))
    }

    function test_applicationSearch() {
        const apps = [
            {name: "Browser", id: "web-browser", keywords: ["Viewer", "Internet"]},
            {name: "Document Viewer", id: "docs"},
            {name: "Viewer Pro", id: "images", genericName: "图片浏览器"}
        ]
        const index = Applications.buildIndex(apps)
        compare(Applications.search(index, "  "), apps)
        compare(Applications.search(index, " viewer "), [apps[2], apps[1], apps[0]])
        compare(Applications.search(index, "图片 pro"), [apps[2]])
        compare(Applications.search(index, "web-browser"), [apps[0]])
        compare(Applications.search(index, "absent"), [])
    }

    function test_localizedLauncher() {
        const app = {id: "luna-files", name: "我的电脑", genericName: "文件管理器"}
        const strings = {
            t: key => key === "computer" ? "我的電腦" : "檔案管理員",
            englishStrings: {computer: "My Computer", fileManager: "File Manager"}
        }
        compare(Applications.displayName(app, strings), "我的電腦")
        const index = Applications.buildIndex([app], strings)
        for (const query of ["電腦", "檔案", "电脑", "文件", "My Computer", "File Manager", "luna-files"])
            verify(Applications.search(index, query)[0] === app, query)
        compare(app.name, "我的电脑")
    }

    function test_columnsAndFirstDesktop() {
        const items = [{key: "computer"}, {key: "trash"}].concat(icons(37))
        const first = Layout.place(items, {}, 1436, 860, 75, 75, true, true)
        compare(first.rows, 11)
        compare(first.columns, 19)
        compare(first.cells.trash, {column: 18, row: 10})
        compare(first.cells.item10, {column: 1, row: 0})
        const packed = Layout.place(items, null, 1436, 860, 75, 75)
        compare(packed.cells.trash, {column: 0, row: 1})
        const restored = Layout.place(items, packed.cells, 1436, 860, 75, 75)
        compare(restored.cells, packed.cells)
    }

    function test_customGrid() {
        const columns = Layout.gridAxis(1276, 75, 48, 8)
        const rows = Layout.gridAxis(760, 75, 72, 6)
        compare(columns.step, 159)
        compare(rows.step, 126)
        compare(Layout.gridAxis(760, 75, 90, 12).count, 8)
        compare(Layout.gridAxis(760, 75, 72, 0).step, 75)
        const grid = Layout.place(icons(49), {}, 1276, 760, columns.step, rows.step,
                                  true, false, columns.count, rows.count)
        compare(grid.cells.item47, {column: 7, row: 5})
        compare(grid.cells.item48, {column: 8, row: 0})
        verify(grid.width > 1276)
    }

    function test_selectedCaptionAvoidsNeighbours() {
        const grid = Layout.place(icons(4), {item0: 0, item1: 1, item2: 10, item3: 13}, 375, 225, 75, 75)
        compare(Layout.captionArea(grid, "item0", 0, 375, 188), {x: 0, width: 188, height: 75})
        compare(Layout.captionArea(grid, "item2", 0, 375, 188), {x: -113, width: 188, height: 150})
        compare(Layout.captionArea(grid, "item2", 150, 225, 188), {x: -75, width: 150, height: 150})
        compare(Layout.captionArea(grid, "item3", 0, 375, 188), {x: 0, width: 75, height: 150})
    }

    function test_reserveExistingBeforeFillingGaps() {
        const saved = {item1: 0, item2: {column: 1, row: 1}, item3: {x: 0, y: 150}}
        const grid = Layout.place(icons(4), saved, 300, 300, 75, 75)
        compare(grid.cells.item0, {column: 0, row: 1})
        compare(grid.cells.item2, saved.item2)
        compare(grid.cells.item3, {column: 0, row: 2})
        const remaining = Layout.place(icons(3), grid.cells, 300, 300, 75, 75)
        compare(remaining.cells.item0, grid.cells.item0)
        compare(remaining.cells.item2, grid.cells.item2)
    }

    function test_freePlacementAndRoundingAtEdges() {
        const corner = {x: 140, y: 140}
        const loose = Layout.place(icons(3), {item1: corner, item2: corner}, 215, 215, 75, 75, false)
        compare(loose.cells.item1, corner)
        compare(loose.cells.item2, corner)
        const snapped = Layout.place(icons(3), loose.cells, 215, 215, 75, 75)
        compare(snapped.cells.item1, {column: 1, row: 1})
        verify(snapped.cells.item2.column !== 1 || snapped.cells.item2.row !== 1)
        const inserted = Layout.insert(snapped, ["item0"], 215, 215)
        compare(inserted.item1, snapped.cells.item1)
        verify(inserted.item0.row < 2 && inserted.item0.column < 2)
    }

    function test_freeImportAtScreenEdges() {
        // Six existing icons fill the first two columns.
        const grid = Layout.place(icons(8), {}, 225, 225, 75, 75, false)
        const keys = ["item6", "item7"]
        const bottom = Layout.insert(grid, keys, 150, 205)
        compare(bottom.item6, {x: 150, y: 150})
        compare(bottom.item7, {x: 150, y: 75})
        const top = Layout.insert(grid, keys, 150, -15)
        compare(top.item6, {x: 150, y: 0})
        compare(top.item7, {x: 150, y: 75})
    }

    function test_smallerScreenPreservesManualPositions() {
        for (const align of [true, false]) {
            const saved = align
                ? {item0: {column: 10, row: 6}, item1: {column: 9, row: 7}}
                : {item0: {x: 766, y: 460}, item1: {x: 684, y: 529}}
            const small = Layout.place(icons(3), saved, 375, 225, 75, 75, align)
            verify(small.positions.item0.x <= 300 && small.positions.item0.y <= 150)
            verify(small.positions.item0.x !== small.positions.item1.x
                || small.positions.item0.y !== small.positions.item1.y)
            const added = Layout.insert(small, ["item2"], 0, 0)
            compare(added.item0, saved.item0)
            compare(added.item1, saved.item1)
            const restored = Layout.place(icons(3), added, 1275, 750, 75, 75, align)
            compare(restored.cells.item0, saved.item0)
            compare(restored.cells.item1, saved.item1)
            const moved = Layout.move(small, ["item0"], -75, -75)
            const back = Layout.place(icons(3), moved, 1275, 750, 75, 75, align)
            compare(back.positions.item0.x, small.positions.item0.x - 75)
            compare(back.positions.item0.y, small.positions.item0.y - 75)
            compare(back.cells.item1, saved.item1)
        }
    }

    function test_groupDragAcrossScreenEdges() {
        const items = icons(2)
        for (const align of [true, false]) {
            for (const size of [[1280, 720, 75], [1440, 900, 94], [800, 600, 112]]) {
                const [width, height, cell] = size
                const layout = Layout.place(items, {}, width, height, cell, cell, align)
                for (const dx of [-2880, 2880]) {
                    const moved = Layout.move(layout, ["item0", "item1"], dx, 1800)
                    const next = Layout.place(items, moved, width, height, cell, cell, align)
                    const {item0, item1} = next.positions
                    compare(item0.x, item1.x)
                    compare(item1.y - item0.y, cell)
                    verify(item0.x >= 0 && item0.x + cell <= width)
                    verify(item0.y >= 0 && item1.y + cell <= height)
                }
            }
        }
    }

    function test_groupDragFromCaption() {
        const items = icons(39)
        const grid = Layout.place(items, {}, 1436, 860, 75, 75)
        const keys = ["item1", "item4", "item24"]
        const moved = Layout.move(grid, keys, 382, 37)
        compare(moved.item1, {column: 5, row: 1})
        compare(moved.item24, {column: 7, row: 2})
        const free = Layout.place(items, moved, 1436, 860, 75, 75, false)
        const pixel = Layout.move(free, keys, 7, 13)
        compare(pixel.item1, {x: 382, y: 88})
        compare(pixel.item24.x - pixel.item1.x, 150)
        compare(Layout.place(items, pixel, 1436, 860, 75, 75).cells, moved)
    }

    function test_groupCollisionAndCopies() {
        const grid = Layout.place(icons(6), {}, 600, 300, 75, 75)
        const keys = ["item1", "item3"]
        const moved = Layout.move(grid, keys, 88, 0)
        compare(moved.item1, {column: 2, row: 1})
        compare(moved.item3, {column: 2, row: 3})
        compare(moved.item5, grid.cells.item5)
        const copies = Layout.move(grid, ["item4", "item5"], 301, -75, keys)
        compare(copies.item4, {column: 4, row: 0})
        compare(copies.item5, {column: 4, row: 2})
        compare(copies.item1, grid.cells.item1)
    }

    function test_autoArrangeReorder() {
        const items = icons(6)
        const keys = ["item0", "item2"]
        compare(Layout.reorder(items, keys, "item2", 2), items.map(item => item.key))
        compare(Layout.reorder(items, keys, "item2", 4),
            ["item1", "item3", "item4", "item0", "item2", "item5"])
    }

    function test_explorerSort() {
        const first = {name: "file 2.txt", type: "txt", size: 12, modified: 200}
        const second = {name: "File 10.png", type: "png", size: 10, modified: 100}
        verify(Layout.compare(first, second, "sort", false) < 0)
        verify(Layout.compare(first, second, "sort", true) > 0)
        verify(Layout.compare(first, second, "sortSize", false) > 0)
        verify(Layout.compare(first, second, "sortType", false) > 0)
        verify(Layout.compare(first, second, "sortModified", false) < 0)
    }
}
