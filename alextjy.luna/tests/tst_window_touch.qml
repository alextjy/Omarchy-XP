import QtTest
import "../WindowOptions.js" as Windows
import "../TouchOptions.js" as Touch

TestCase {
    name: "WindowTouchOptions"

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
