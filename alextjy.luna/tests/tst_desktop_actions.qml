import QtQuick
import QtTest
import "../Artwork.js" as Artwork
import "../DesktopShortcuts.js" as Shortcuts
import "../DesktopDrop.js" as Drop
import "../DesktopLayout.js" as Layout
import "../StartNavigation.js" as Navigation

TestCase {
    name: "DesktopActions"

    function test_fileActions() {
        const types = {
            archiveExtensions: [".zip"], volumeExtensions: [".hc"],
            ageExtensions: [".age", ".age.txt"], vaultMarkers: ["vault.cryptomator"]
        }
        compare(Artwork.fileArt("secret.HC", false, types), "veracrypt")
        compare(Artwork.fileArt("docs.zip.AGE.txt", false, types), "age")
        compare(Artwork.fileArt("vault.cryptomator", false, types), "cryptomator")
        compare(Artwork.fileArt("VAULT.cryptomator", false, types), "file")
        compare(Artwork.fileArt("secret.hc", true, types), "folder")
        compare(Artwork.fileArt("docs.ZIP", false, types), "archive")
        compare(Artwork.fileArt("notes.txt", false, {}), "text")
    }

    function test_icons() {
        const files = [{key: "file:照片", name: "照片", art: "folder"}]
        const ids = ["luna:file:照片", "luna:file:../a", "luna:trash", "editor", "missing", "luna-files"]
        const strings = {t: key => key === "shortcutTo" ? "%1 link" : key}
        const preferences = {order: ["app:editor", "stale", "app:editor", "app:luna:file:照片"]}
        const icons = Shortcuts.icons(ids, files, "/desktop", true, strings, preferences,
            id => id === "missing" || id === "luna:trash" ? null : {id})
        compare(icons.map(item => item.key), ["app:editor", "app:luna:file:照片", "computer",
            "network", "broadband", "trash", "app:luna:trash", "file:照片"])
        compare(icons[1].link, "/desktop/照片")
        compare(icons[1].art, "folder")
        compare(icons[1].name, "照片 link")
        compare(icons[6].art, "full")
    }

    function test_editAndUndo() {
        const ids = ["a", "b", "c"]
        const saved = {"app:b": {column: 2, row: 1}}
        compare(Shortcuts.edit(ids, ["b", "luna-files"], [], saved), null)
        const change = Shortcuts.edit(ids, ["d"], ["b", "c"], saved)
        compare(change.ids, ["a", "d"])
        compare(change.keys, ["app:d"])
        const positions = {}
        const undo = Shortcuts.restore(["a", "d", "c"], change.deleted, positions)
        compare(undo.restored, ["a", "b", "d", "c"])
        compare(undo.keys, ["app:b"])
        compare(undo.positions, saved)
        compare(positions, {})
        compare(ids, ["a", "b", "c"])
    }

    function test_drop() {
        const file = {key: "file:a", path: "/desk/a"}
        const folder = {key: "file:b", path: "/desk/b", art: "folder"}
        const trash = {key: "trash"}
        const items = [file, folder, trash]
        const grid = Layout.place(items, {}, 300, 225, 75, 75)
        const keys = [file.key]
        compare(Drop.preview([file], keys, folder, false, Qt.ControlModifier).action, "copyHere")
        compare(Drop.preview([file], keys, trash, false, Qt.AltModifier).action, "moveHere")
        compare(Drop.preview(items, keys, folder, false, Qt.ControlModifier).destination, null)
        const request = {anchor: file.key, keys, paths: [file.path], dx: 0, dy: 75}
        function resolve(action, auto = false) {
            return Drop.resolve(request, action, grid, items, auto, "/desk")
        }
        compare(resolve("moveHere", true).patch.order, [folder.key, file.key, trash.key])
        // The next row is occupied. Moving one column right has room.
        compare(resolve("moveHere"), null)
        request.dx = 75
        compare(resolve("moveHere").patch.positions, Layout.move(grid, keys, 75, 75))
        compare(resolve("moveHere").patch.positions[file.key], {column: 1, row: 1})
        verify(resolve("linkHere").shortcut)
        compare(resolve("copyHere").args, ["/desk", file.path])
        request.destination = folder
        compare(resolve("linkHere").command, "link")
        compare(resolve("moveHere").args, [folder.path, file.path])
        // While a right-drag menu is open the folder can become a file
        // at the exact same location, retaining its desktop key.
        items[1] = {key: folder.key, path: folder.path, art: "text"}
        compare(resolve("moveHere"), null)
        items[1] = folder
        request.destination = trash
        compare(resolve("moveHere").command, "delete")
        request.destination = {key: "gone"}
        compare(resolve("moveHere"), null)
        request.destination = null
        request.keys = [file.key, "gone"]
        compare(resolve("copyHere"), null)
    }

    function test_returnDragToTemporaryPosition() {
        const items = [{key: "a"}, {key: "b"}]
        for (const align of [true, false]) {
            const saved = align ? {a: {column: 9, row: 6}} : {a: {x: 684, y: 470}}
            const grid = Layout.place(items, saved, 300, 225, 75, 75, align)
            const request = {anchor: "a", keys: ["a"], paths: [], dx: 0, dy: 0}
            // Cross the drag threshold, then come back to the original slot.
            compare(Drop.resolve(request, "moveHere", grid, items, false, "/desk"), null)
            request.dx = align ? -10 : 10
            compare(Drop.resolve(request, "moveHere", grid, items, false, "/desk"), null)
            request.dx = -75
            const change = Drop.resolve(request, "moveHere", grid, items, false, "/desk")
            const restored = Layout.place(items, change.patch.positions, 1200, 750, 75, 75, align)
            compare(restored.positions.a.x, grid.positions.a.x - 75)
            compare(restored.positions.a.y, grid.positions.a.y)
        }
    }

    function test_navigation() {
        const apps = [{text: "Apps", submenu: true}, {text: "Books", hovered: true},
                      {text: "Archive", height: 20, viewport: {height: 60}}]
        const settings = {text: "Settings"}
        const power = {text: "Power"}
        const groups = [apps, [settings], [{text: "Lock"}, power]]
        function navigate(key, cursor, extra = {}) {
            return Navigation.resolve(Object.assign({key, text: ""}, extra), groups, cursor, settings, power)
        }
        compare(navigate(Qt.Key_Down, null).target, apps[2])
        compare(navigate(Qt.Key_Up, apps[0]).target, apps[2])
        compare(navigate(Qt.Key_PageUp, apps[2]).target, apps[0])
        compare(navigate(Qt.Key_Right, apps[2]).target, settings)
        compare(navigate(Qt.Key_Right, power).target, groups[2][0])
        compare(navigate(Qt.Key_Tab, apps[0], {modifiers: Qt.ShiftModifier}),
                {target: groups[2][0], trim: true})
        verify(navigate(Qt.Key_Right, apps[0]).expand)
        verify(navigate(Qt.Key_Return, apps[1]).click)
        compare(navigate(Qt.Key_Enter, apps[1], {isAutoRepeat: true}), {})
        compare(navigate(Qt.Key_A, apps[0], {text: "A"}).target, apps[2])
        compare(navigate(Qt.Key_F1, apps[0]), null)
    }
}
