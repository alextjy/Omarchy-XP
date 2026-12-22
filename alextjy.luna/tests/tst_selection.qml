import QtTest
import "../SelectionOptions.js" as Clip

TestCase {
    name: "Selection"

    function test_oldAndPartialSettings() {
        for (const saved of [undefined, false, {items: ["unknown"], engine: "__proto__"}]) {
            const options = Clip.normalize(saved)
            verify(options.automatic)
            compare(options.engine, "Google")
            compare(options.items, Clip.defaults)
        }
        const options = Clip.normalize({items: ["cut", "copy", "cut", "unknown"], excluded: [" Editor ", 4]})
        compare(options.items, ["cut", "copy"])
        verify(Clip.blocked(options, "editor"))
        verify(Clip.blocked(options, "org.keepassxc.KeePassXC"))
        verify(!Clip.blocked(options, "editor2"))
    }

    function test_actionsFollowSelection() {
        const options = Clip.normalize()
        const value = {text: "Hello"}
        compare(Clip.available(options, value, true), ["copy", "search", "translate"])
        value.terminal = true
        compare(Clip.available(options, value, true), ["copy", "paste", "search", "translate"])
        value.terminal = false
        value.editable = true
        value.link = "https://omarchy.org"
        compare(Clip.available(options, value, false), ["copy", "cut", "link", "search", "translate"])
        compare(Clip.available(options, {text: "", editable: true}, true), ["paste"])
        compare(Clip.available(options, {text: "", editable: true}, false), [])
        compare(Clip.available(options, {text: "a".repeat(2049)}, true), ["copy"])
    }

    function test_localActionsRequireRegistrationAndExplicitEnablement() {
        const id = "local:unique-lines"
        const registered = Clip.patch({items: ["copy", id], future: 1}, {local: ["unique-lines", "sample"]})
        compare(registered.future, 1)
        compare(registered.items, ["copy"])
        compare(Clip.available(Clip.normalize(registered), {text: "abc"}, false), ["copy"])
        const enabled = Clip.normalize(Clip.patch(registered, {items: [id, "copy", id, "local:missing"]}))
        compare(Clip.available(enabled, {text: "x".repeat(3000)}, false), [id, "copy"])
        compare(Clip.available(enabled, {text: ""}, true), [])
        compare(Clip.title(id, enabled, null), "L1 · unique-lines")
        compare(Clip.glyph("local:sample", enabled), "L2")
        const removed = Clip.patch(enabled, {local: []})
        compare(Clip.patch(removed, {local: enabled.local}).items, ["copy"])
        compare(Clip.patch(enabled, {template: "https://example.org/?q={text}"}).items, [id, "copy", "custom"])
    }

    function test_localNamesAreBoundedAndNeverPaths() {
        const names = ["one", "../two", "/tmp/path", "sh -c", "two.sh", "a\n", "", "a".repeat(33), "one",
                       "-flag", 42, null, "2_ok-3"]
        compare(Clip.normalize({local: names}).local, ["one", "2_ok-3"])
        compare(Clip.localNames(Array.from({length: 10}, (_, i) => "id" + i)).length, Clip.maxLocal)
        compare(Clip.normalize({items: ["local:one"]}).items, Clip.defaults)
    }

    function test_explicitDestinations() {
        const options = Clip.normalize({engine: "DuckDuckGo", template: "https://example.org/?query={text}"})
        const value = {text: "<img src='x'>\n 中文 & #x"}
        const encoded = encodeURIComponent(value.text)
        compare(Clip.url("search", options, value, "en"), "https://duckduckgo.com/?q=" + encoded)
        compare(Clip.url("custom", options, value, "en"), "https://example.org/?query=" + encoded)
        verify(Clip.url("translate", options, value, "zh-TW").includes("tl=zh-TW&text=" + encoded))
        for (const url of ["file:///{text}", "https://{text}/", "javascript:alert(1)", "https://host/no-query",
                          "https://./{text}", "https://host:99999/?q={text}", "https://host/?q={TEXT}"])
            compare(Clip.normalize({template: url}).template, "")
    }

    function test_transformations() {
        const options = Clip.normalize({items: ["upper", "lower", "join"]})
        compare(Clip.available(options, {text: "abc"}, false), ["upper"])
        const value = "  Ab c\r\n  \n 你好   "
        compare(Clip.copied("join", value), "Ab c 你好")
        compare(Clip.copied("copy", value), value)
        compare(Clip.copied("upper", "Straße"), "STRASSE")
        compare(Clip.copied("lower", "ÅNGSTRÖM"), "ångström")
    }

    function test_positionStaysOnSelectedScreen() {
        const left = Clip.placement(2, 6, false, 220, 54, 320, 200, 10)
        compare(left.left, 0)
        verify(left.below)
        compare(left.top, 16)
        const right = Clip.placement(318, 199, true, 220, 54, 320, 200, 10)
        compare(right.left, 100)
        verify(!right.below)
        compare(right.top, 135)
    }
}
