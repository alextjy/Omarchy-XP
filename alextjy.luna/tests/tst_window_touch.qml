import QtTest
import "../WindowOptions.js" as Windows
import "../TouchOptions.js" as Touch
import "../Settings.js" as Settings
import "../InputOptions.js" as Inputs

TestCase {
    name: "WindowTouchOptions"

    function test_headlessChoicesFollowGuiOptions() {
        const catalog = Settings.catalog(Settings.normalize({}), null)
        for (const [name, value] of Object.entries(Windows.defaults)) {
            const key = "windows." + name
            const entry = catalog[key]
            compare(entry.default, value, key)
            if (typeof value === "string") compare(entry.choices, Windows.choices(name), key)
            if (Windows.ranges[name]) {
                const [low, high] = Windows.ranges[name]
                compare([entry.minimum, entry.maximum], [low, high], key)
                for (const limit of [low, high])
                    verify(!Settings.edit({}, {patch: {[key]: limit}, scopes: ["theme"]}).error, key)
                for (const outside of [low - 1, high + 1])
                    compare(Settings.edit({}, {patch: {[key]: outside}, scopes: ["theme"]}).error, "invalid", key)
            }
        }
        compare(catalog.touchRules.actions, Touch.groups)
        compare(catalog.touchRules.modifiers, Touch.modifiers)
        for (const id of Touch.devices) compare(catalog.touchRules.devices[id], Touch.inputs(id), id)
        const shortcuts = catalog["inputSources.shortcuts"]
        compare(shortcuts.keys, Object.keys(Touch.codes))
        compare(shortcuts.kinds, Inputs.triggers)
        compare(shortcuts.sources, Inputs.actions)
        compare(catalog["inputSources.rules"].kinds, Inputs.scopes)
        compare(catalog["inputSources.rules"].top, Inputs.modes)
    }

    function test_headlessGridUsesTheLiveDesktopAndFilePermissions() {
        const desktop = {iconGrid: {ready: true, horizontal: {limit: 9}, vertical: {limit: 4}},
                         icons: [{key: "computer"}, {key: "trash"}]}
        const model = {positions: {"computer": {column: 2, row: 1}}}
        const boundary = Settings.edit(model, {patch: {iconRows: 5}, scopes: ["theme"]}, desktop)
        compare(boundary.error, "invalid")
        const denied = Settings.edit(model, {patch: {sortMode: "sort"}, scopes: ["theme"]}, desktop)
        compare(denied.error, "permission")
        compare(denied.key, "positions")
        const applied = Settings.edit(model, {patch: {sortMode: "sort"}, scopes: ["theme", "files"]}, desktop)
        compare(applied.next.positions, {})
        const manual = Settings.edit(applied.next, {patch: {sortMode: ""}, scopes: ["theme", "files"]}, desktop)
        compare(manual.next.order, ["computer", "trash"])
        compare(model.positions.computer.row, 1)
    }

    function test_autoArrangePreservesLegacyCellOrder() {
        const saved = {positions: {trash: 12, network: 2, computer: 0}}
        const patch = {autoArrange: true}
        const expected = ["computer", "network", "trash"]
        compare(Settings.arrange(Settings.normalize(saved), patch).order, expected)
        const applied = Settings.edit(saved, {patch, scopes: ["theme", "files"]})
        compare(applied.next.order, expected)
        compare(applied.next.positions, {})
    }

    function test_autoArrangeMixedPositions() {
        const positions = {last: 5, second: {column: 0, row: 1}, first: 0}
        const patch = {autoArrange: true}
        const scopes = ["theme", "files"]
        const saved = {positions, iconRows: 3}
        compare(Settings.edit(saved, {patch, scopes}).next.order, ["first", "second", "last"])
        positions.middle = {x: 80, y: 0}
        const layout = {positions: {first: {x: 0, y: 0}, second: {x: 0, y: 80},
                                    middle: {x: 80, y: 0}, last: {x: 80, y: 160}}}
        const desktop = {iconGrid: {ready: true, horizontal: {limit: 8}, vertical: {limit: 5}, layout}}
        compare(Settings.edit(saved, {patch, scopes}, desktop).next.order, ["first", "second", "middle", "last"])
    }

    function test_legacyPinchSettings() {
        compare(Windows.normalize().barIn, "centerWindow")
        compare(Windows.normalize({unsnapAll: false}).barIn, "disabled")
        const options = Windows.normalize({unsnapAll: false, barIn: "expose", barOut: "restore"})
        compare(options.barIn, "expose")
        compare(options.barOut, "restore")
        verify(Windows.luaTable(options).includes('barIn="expose",barOut="restore"'))
    }

    function test_actionDomains() {
        const settings = Windows.normalize({
            barOut: "closeApp", buttonIn: "topRight", buttonOut: "restore", edgeDown: "close",
            threshold: 9, pinch: 60, holdTime: 1500, turnAngle: 4
        })
        compare(settings.barOut, "disabled")
        compare(settings.buttonIn, "topRight")
        compare(settings.buttonOut, "restore")
        compare(settings.edgeDown, "disabled")
        compare(settings.threshold, 36)
        compare(settings.pinch, 60)
        compare(settings.holdTime, 1500)
        compare(settings.turnAngle, 25)
        for (const key of Object.keys(Windows.defaults)) {
            const value = Windows.defaults[key]
            if (typeof value === "string") verify(Windows.choices(key).includes(value), key)
        }
    }

    function test_specificAndGlobalRules() {
        const globalRule = Touch.create("pad3", "swipeRight", "rightHalf")
        const exception = Object.assign({}, globalRule, {app: "org.qt.App", action: "passThrough"})
        const disabled = Object.assign({}, globalRule, {trigger: "swipeDown", enabled: false})
        const rotated = Touch.create("pad2", "rotateRight", "tabNext")
        const rules = Touch.normalize([globalRule, disabled, exception, exception, rotated])
        compare(rules.length, 4)
        const lua = Touch.luaTable(rules)
        verify(lua.includes('action="rightHalf"'))
        verify(lua.includes('app="org.qt.App",focus=false,action="passThrough"'))
        verify(!lua.includes('index=1}'))
        verify(lua.includes('action="sendKeys",code=109,mask=4,index=3'))
        compare(Touch.normalize([]).length, 0)
        compare(Touch.normalize().length, 4)
    }

    function test_previewDirection() {
        const directions = [...Touch.cardinal, ...Touch.diagonal]
        const reversed = ["swipeRight", "swipeLeft", "swipeDown", "swipeUp",
                          "swipeBottomRight", "swipeBottomLeft", "swipeTopRight", "swipeTopLeft"]
        for (const device of Touch.devices) {
            for (const trigger of Touch.inputs(device)) {
                const opposite = reversed[directions.indexOf(trigger)] ?? trigger
                compare(Touch.physicalTrigger(trigger, false), trigger)
                compare(Touch.physicalTrigger(trigger, true), opposite)
            }
        }
    }

    function test_localActionsKeepTargetsInShell() {
        const script = Touch.create("pad4", "swipeLeft", "runScript")
        script.value = "/scripts/shortcut.sh"
        const lua = Touch.luaTable([script], 1797703911745)
        verify(lua.includes("revision=1797703911745"))
        verify(lua.includes('action="runScript"'))
        verify(!lua.includes(script.value))
    }

    function test_localizedKeyNames() {
        const strings = {t: (key, fallback) => key === "key.PageUp" ? "上翻页" : fallback}
        const choice = Touch.keyChoices(strings).find(item => item.label === "上翻页")
        compare(choice.value, "PageUp")
        const rule = Touch.create("pad3", "swipeRight", "sendKeys")
        rule.value = Touch.chord("Ctrl", choice.value)
        compare(Touch.actionName(rule, strings), "Ctrl+上翻页")
        compare(rule.value, "Ctrl+PageUp")
        verify(Touch.luaTable([rule]).includes('action="sendKeys",code=104,mask=4'))
    }

    function test_inputConflict() {
        const trigger = Touch.create("touchKeyboard", "Space", "expose")
        trigger.mods = "Ctrl+Alt"
        const input = {enabled: true, shortcuts: [{kind: "chord", key: "Space", mods: "Ctrl+Alt", enabled: true}]}
        verify(Touch.inputConflict(trigger, input))
        verify(!Touch.inputConflict(Object.assign({}, trigger, {action: "passThrough"}), input))
        verify(!Touch.inputConflict(Object.assign({}, trigger, {mods: "Ctrl"}), input))
        input.shortcuts[0].enabled = false
        verify(!Touch.inputConflict(trigger, input))
    }
}
