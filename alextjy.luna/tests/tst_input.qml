import QtTest
import "../InputOptions.js" as Inputs

TestCase {
    name: "InputOptions"

    function test_disabledByDefault() {
        const options = Inputs.normalize()
        compare(options.enabled, false)
        compare(options.fallback, "keep")
        compare(Inputs.luaTable(options, []), "{}")
    }

    function test_validateRules() {
        const options = Inputs.normalize({
            enabled: true, fallback: "unknown", duration: -1,
            rules: [
                {kind: "site", match: " https://EXAMPLE.COM/Docs/ ", source: "xkb:us"},
                {kind: "site", match: "example.com/Docs", source: "fcitx:pinyin"},
                {kind: "site", match: "example.com@other.com"},
                {kind: "program", match: "/bin/vim"},
                {kind: "app", match: "foot\nbad"},
                {kind: "app", match: "foot", top: "media", punctuation: true},
                {kind: "app", match: "kitty", top: "function", enabled: false}
            ]
        })
        compare(options.fallback, "keep")
        compare(options.duration, 900)
        compare(options.rules.length, 3)
        compare(options.rules[0].match, "example.com/Docs")
        const lua = Inputs.luaTable(options, [])
        verify(lua.includes('app="foot",punctuation=true,top="media"'))
        verify(lua.includes("watchField=true"))
        verify(!lua.includes("kitty"))
        verify(!lua.includes("example.com"))
        verify(Inputs.conflicts({kind: "title", match: "Terminal"}, {kind: "title", match: "terminal"}))
    }

    function test_shortcutConflictsAndMissingSources() {
        const options = Inputs.normalize({enabled: true, shortcuts: [
            {kind: "chord", mods: "", key: "A", source: "next"},
            {kind: "tap", mods: "Shift", source: "show"},
            {kind: "double", mods: "Shift", source: "next"},
            {kind: "chord", mods: "Ctrl+Alt", key: "Space", source: "fcitx:pinyin"},
            {kind: "double", mods: "Ctrl+Shift", source: "last"}
        ]})
        compare(options.shortcuts.length, 3)
        const lua = Inputs.luaTable(options, [])
        verify(lua.includes("index=0,key=0,mods=1,twice=false"))
        verify(!lua.includes("index=1"))
        verify(lua.includes("index=2,key=0,mods=5,twice=true"))
        const ready = Inputs.luaTable(options, [{value: "fcitx:pinyin"}])
        verify(ready.includes("index=1,key=57,mods=12"))
    }
}
