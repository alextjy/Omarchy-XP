import QtTest
import QtQuick
import ".." as Luna
import "../ShelfOptions.js" as Shelf

TestCase {
    id: tests
    name: "Shelf"

    Component {
        id: tracking
        Luna.ShelfClipboard {
            selection: ({excluded: ["private-client"]})
            manager: QtObject {
                property bool historyLoaded: true
                property var history: ["legacy"]
                property var persistableEntry: null
                function add(entry) {
                    persistableEntry = entry
                    history = [Object.assign({}, entry)].concat(history.filter(item => item.text !== entry.text))
                }
            }
        }
    }

    function test_clipboardCopyAndHistoryChanges() {
        const clips = createTemporaryObject(tracking, tests)
        const service = clips.manager
        const editor = {appId: "org.example.Editor", name: "Editor", title: "private title"}
        compare(clips.sources().items[0].source, "unknown")
        clips.offered(editor, true, false)
        service.add({type: "text", text: "private content\n"})
        clips.offered({appId: "other"}, true, false)
        service.add({type: "text", text: "private content"})
        compare(clips.sources().items, [
            {index: 0, type: "text", source: "inferred", appId: "other", app: "other"},
            {index: 1, type: "text", source: "inferred", appId: editor.appId, app: editor.name},
            {index: 2, type: "text", source: "unknown", appId: "", app: ""}
        ])
        service.history = service.history.slice(1)
        compare(clips.history[0].origin.app, "Editor")
        clips.offered({appId: "viewer"}, true, false)
        service.add({type: "text", text: "private content\n"})
        compare(clips.history[0].origin.app, "viewer")
        service.history = []
        compare(clips.sources().items, [])
        service.history = ["private content\n"]
        compare(clips.history[0].origin, null)
        clips.manager = null
        compare(clips.sources(), {error: "unavailable"})
    }

    function test_clipboardRejectsUnsafeAndAmbiguousSources() {
        const clips = createTemporaryObject(tracking, tests)
        const service = clips.manager
        const app = {appId: "viewer"}
        for (const appId of ["", "org.quickshell", "org.keepassxc.KeePassXC", "Private-Client", "/private/path"]) {
            clips.offered({appId}, true, false)
            service.add({type: "text", text: "same"})
            compare(clips.history[0].origin, null)
        }
        clips.offered(app, true, false)
        clips.offers.text.until = 0
        service.add({type: "text", text: "late"})
        compare(clips.history[0].origin, null)
        clips.offered(app, true, false)
        service.persistableEntry = {type: "text", text: "missing"}
        service.history = ["unrelated"]
        compare(clips.history[0].origin, null)
        clips.offered(app, true, false)
        clips.offered({appId: "terminal"}, true, false)
        service.add({type: "text", text: "one"})
        service.add({type: "text", text: "two"})
        compare(clips.sources().items.map(item => item.source), ["unknown", "unknown", "unknown"])
        clips.offered(app, true, false)
        clips.offered(app, true, false)
        service.add({type: "text", text: "three"})
        compare(clips.history[0].origin.app, "viewer")
        clips.offered({appId: "terminal"}, true, false)
        service.add({type: "text", text: "four"})
        compare(clips.history[0].origin, null)
    }

    function test_phoneOnlyReceivesNewEligibleText() {
        const clips = createTemporaryObject(tracking, tests)
        const sent = []
        clips.phone = {copied: text => sent.push(text)}
        clips.manager.history = ["restored"]
        clips.offered({appId: "private-client"}, true, false)
        clips.manager.add({type: "text", text: "private"})
        clips.offered({appId: "photo"}, true, true)
        clips.manager.add({type: "image", path: "photo"})
        clips.manager.add({type: "text", text: "caption"})
        clips.offered({appId: "explorer"}, true, false, false)
        clips.manager.add({type: "text", text: "file:///private/file"})
        clips.offered({appId: "private-client"}, true, false)
        clips.offers.text.until = 0
        clips.manager.add({type: "text", text: "new"})
        compare(sent, ["new"])
    }

    function test_clipboardIndependentWatchersAndReplacedImages() {
        const clips = createTemporaryObject(tracking, tests)
        const service = clips.manager
        const image = {type: "image", path: "/private/location.png", inode: "42", gen: 1}
        clips.offered({appId: "photo"}, true, true)
        service.add(image)
        service.add({type: "text", text: "caption"})
        compare(clips.sources().items[1], {index: 1, type: "image", source: "inferred", appId: "photo", app: "photo"})
        compare(clips.history[0].origin.app, "photo")
        service.history = [Object.assign({}, image, {gen: 2, inode: "43"})]
        compare(clips.history[0].origin, null)
    }

    function test_clipboardPinAndReplayKeepOnlyTheOriginalCopy() {
        const clips = createTemporaryObject(tracking, tests)
        const service = clips.manager
        const text = {type: "text", text: "pinned"}
        clips.offered({appId: "editor"}, true, false)
        service.add(text)
        const original = JSON.parse(JSON.stringify(clips.history[0]))
        clips.rememberPin("file-version", original.origin)
        compare(clips.pinnedOrigins.get("file-version").app, "editor")
        clips.reusing(original)
        clips.offered(null, true, false)
        service.add(Object.assign({}, text))
        compare(clips.history[0].origin.app, "editor")
        compare(clips.pinnedOrigins.size, 1)
        clips.offered({appId: "browser"}, true, false)
        service.add(Object.assign({}, text))
        clips.rememberPin("late", original.origin)
        compare(clips.pinnedOrigins.size, 0)
        compare(clips.history[0].origin.app, "browser")
    }

    function test_defaultsAndCombination() {
        for (const saved of [undefined, null, false, {edge: "__proto__", items: ["other"], delay: -1}]) {
            const options = Shelf.normalize(saved)
            compare(options.edge, "top")
            compare(options.delay, 350)
            compare(options.items, Shelf.kinds)
        }
        const options = Shelf.normalize({enabled: false, delay: 0, edge: "right", items: ["files", "tasks", "tasks"]})
        verify(!options.enabled)
        compare(options.items, ["files", "tasks"])
        compare(options.edge, "right")
        compare(options.delay, 0)
    }

    function test_dropTargets() {
        compare(Shelf.target(Shelf.kinds, "tasks", true), "files")
        compare(Shelf.target(Shelf.kinds, "tasks", false), "tasks")
        compare(Shelf.target(["tasks", "clipboard"], "", false), "tasks")
        compare(Shelf.target(["files"], "", false), "files")
        compare(Shelf.target(["files", "clipboard", "notes"], "", false), "clipboard")
        compare(Shelf.target(["notes"], "notes", true), "")
        compare(Shelf.localPaths(["file:///a%20b", "file://localhost/a%23b"]), ["/a b", "/a#b"])
        for (const path of ["file:///a/%2E%2E/file", "file://remote/share", "https://example.org", "file:///a%00"]) {
            compare(Shelf.localPaths(["file:///valid", path]), [])
        }
    }

    function test_editPreservesTaskFormatting() {
        const rows = Shelf.taskLines("  * [X]\tkeep\n- [ ]   edit\n+ [ ]next\n")
        rows[1].done = true
        rows[1].label = "updated"
        compare(Shelf.markdown(rows), "  * [X]\tkeep\n- [x]   updated\n+ [ ]next\n")
    }

    function test_markdownPreservesAdditionalLines() {
        const text = "Description\n- [ ] one\n  * [x] two\n\nMore text\n"
        const rows = Shelf.taskLines(text)
        compare(Shelf.markdown(rows), text)
        rows[1].done = true
        rows[2].label = "second"
        compare(Shelf.markdown(rows), "Description\n- [x] one\n  * [x] second\n\nMore text\n")
    }
}
