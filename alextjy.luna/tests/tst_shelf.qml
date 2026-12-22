import QtTest
import "../ShelfOptions.js" as Shelf

TestCase {
    name: "Shelf"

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
