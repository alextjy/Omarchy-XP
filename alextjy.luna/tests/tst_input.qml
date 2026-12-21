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
        const available = Inputs.activeShortcuts(options, [])
        const lua = Inputs.luaTable(options, available, 128)
        verify(lua.includes("index=128,key=0,mods=1,twice=false"))
        verify(!lua.includes("key=57"))
        verify(lua.includes("index=129,key=0,mods=5,twice=true"))
        compare(Inputs.shortcutAction(available, 128, "luna-input,key,129"), "last")
        const all = Inputs.activeShortcuts(options, [{value: "fcitx:pinyin"}])
        const ready = Inputs.luaTable(options, all, 256)
        verify(ready.includes("index=257,key=57,mods=12"))
        verify(!ready.includes("fcitx:pinyin"))
        compare(Inputs.shortcutAction(all, 256, "luna-input,key,129"), "")
    }

    function test_incompleteShortcutsDoNotClaimKeys() {
        const options = Inputs.normalize({enabled: true, shortcuts: [
            [], {}, {kind: "chord", mods: "Ctrl"}, {kind: "chord", key: "T"}, {kind: "tap"},
            {kind: "chord", mods: "Ctrl+Alt", key: "Space", source: "last"},
            {kind: "double", mods: "Shift", source: "show"}
        ]})
        compare(options.shortcuts.map(rule => rule.source), ["last", "show"])
        const lua = Inputs.luaTable(options, options.shortcuts, 128)
        verify(lua.includes("index=128,key=57,mods=12,twice=false"))
        verify(lua.includes("index=129,key=0,mods=1,twice=true"))
        verify(!lua.includes("index=130"))
    }

    function test_queuedShortcutCannotSelectReplacement() {
        const chord = Inputs.create(true)
        const tap = {kind: "tap", mods: "Shift", source: "last"}
        const initial = Inputs.normalize({enabled: true, shortcuts: [chord, tap]})
        const reordered = Inputs.normalize({enabled: true, shortcuts: [tap, chord]})
        const edited = Inputs.normalize({enabled: true, shortcuts: [Object.assign({}, chord, {source: "show"}), tap]})
        // Frames since 1.6 echo the unsigned index unchanged.
        function event(options, base) {
            const table = Inputs.luaTable(options, options.shortcuts, base)
            return "luna-input,key," + /index=(\d+),key=/.exec(table)[1]
        }
        const old = event(initial, 128)
        const moved = event(reordered, 256)
        const changed = event(edited, 384)
        verify(old !== moved && old !== changed)
        compare(Inputs.shortcutAction(initial.shortcuts, 128, old), "next")
        compare(Inputs.shortcutAction(reordered.shortcuts, 256, old), "")
        compare(Inputs.shortcutAction(reordered.shortcuts, 256, moved), "last")
        compare(Inputs.shortcutAction(edited.shortcuts, 384, old), "")
        compare(Inputs.shortcutAction(edited.shortcuts, 384, changed), "show")
    }

    function test_shortcutEventBounds() {
        const options = Inputs.normalize({enabled: true, shortcuts: [Inputs.create(true)]})
        const base = 0x100000000 - Inputs.maxRules
        verify(Inputs.luaTable(options, options.shortcuts, base).includes("index=" + base + ","))
        const prefix = "luna-input,key,"
        compare(Inputs.shortcutAction(options.shortcuts, base, prefix + base), "next")
        for (const id of ["", "0", "127", " " + base, "+" + base, "0" + base, base + ".0",
                          base + "e0", base + ",1", base + "\n", base + 1, 4294967296, "NaN"])
            compare(Inputs.shortcutAction(options.shortcuts, base, prefix + id), "", String(id))
        const previous = Inputs.shortcutRevision
        try {
            Inputs.shortcutRevision = base / Inputs.maxRules
            compare(Inputs.nextShortcutBase(), Inputs.maxRules)
            compare(Inputs.nextShortcutBase(), 2 * Inputs.maxRules)
        } finally {
            Inputs.shortcutRevision = previous
        }
    }
}
