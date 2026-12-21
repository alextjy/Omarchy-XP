import QtTest
import "../McpOptions.js" as Mcp
import "../InputOptions.js" as Inputs
import "../ResourceStats.js" as Resources
import "../WindowOptions.js" as Windows

TestCase {
    name: "McpOptions"

    function preferences() {
        return {
            ready: true, mcpEnabled: true, mcpThemeWrite: true, mcpSystemWrite: false,
            showIcons: true, updateInterval: 60, updateIntervals: [0, 60],
            wallpaperLimits: [0, 30], wallpaperBatteryLimit: 30,
            windows: Windows.normalize(), resourceOptions: Resources.normalize(),
            inputOptions: Inputs.normalize(), touchRules: [{script: "private"}],
            update(changes) { Object.assign(this, changes); return true },
            setWindowOption(key, value) { this.windows[key] = value; return true },
            setResourceOptions(changes) { Object.assign(this.resourceOptions, changes); return true },
            setInputOptions(changes) { Object.assign(this.inputOptions, changes); return true }
        }
    }

    function request(prefs, args, locked = false) {
        return Mcp.handle(prefs, locked, JSON.stringify(args))
    }

    function test_accessAndRevocation() {
        const prefs = preferences()
        const write = {action: "set", key: "showIcons", value: false}
        const session = {WAYLAND_DISPLAY: "wayland-1", HYPRLAND_INSTANCE_SIGNATURE: "test"}
        const access = Mcp.handle(prefs, false, JSON.stringify({action: "access"}), null, session)
        compare(access, {theme: true, system: false, session})
        compare(request(prefs, write, true).error, "locked")
        prefs.mcpThemeWrite = false
        compare(request(prefs, write).error, "readOnly")
        const catalog = request(prefs, {action: "get"}).settings
        verify(!JSON.stringify(catalog).includes("private"))
        verify(!("mcpEnabled" in catalog))
        prefs.mcpEnabled = false
        compare(request(prefs, {action: "get"}).error, "disabled")
        prefs.ready = false
        compare(request(prefs, write).error, "unavailable")
        verify(prefs.showIcons)
    }

    function test_boundedChanges() {
        const prefs = preferences()
        for (const [key, value] of [["mcpSystemWrite", true], ["__proto__", true], ["constructor", 1],
                 ["touchRules", []], ["inputSources.rules", []], ["resources.app", "app:fake"],
                 ["resources.items", []], ["resources.items", ["cpu", "cpu"]], ["windows.gap", 33],
                 ["windows.edgeUp", "close"], ["showIcons", "false"], ["updateInterval", 7]]) {
            compare(request(prefs, {action: "set", key, value}).error, "invalid", key)
        }
        for (const [key, value] of [["windows.gap", 8], ["resources.items", ["cpu", "gpu"]],
                 ["inputSources.duration", 1500], ["wallpaperBatteryLimit", 0]]) {
            compare(request(prefs, {action: "set", key, value}).current, value, key)
            compare(request(prefs, {action: "get", key}).settings[key].current, value)
        }
        const stale = {action: "set", key: "windows.gap", value: 10, expected: 0}
        compare(request(prefs, stale).error, "conflict")
        compare(prefs.windows.gap, 8)
        prefs.update = () => false
        compare(request(prefs, {action: "set", key: "showIcons", value: false}).error, "save")
        verify(prefs.showIcons)
    }

    function test_desktopControlsFollowTheGrid() {
        const prefs = preferences()
        prefs.sortModes = ["sortSize"]
        prefs.sortMode = ""
        const desktop = {
            iconGrid: {ready: true, horizontal: {limit: 12}, vertical: {limit: 5}},
            sortIcons(key, descending) { return prefs.update({sortMode: key, descending}) }
        }
        function set(key, value) {
            return Mcp.handle(prefs, false, JSON.stringify({action: "set", key, value}), desktop)
        }
        compare(set("iconRows", 6).error, "invalid")
        compare(set("iconColumns", 6).current, 6)
        compare(set("descending", true).error, "invalid")
        compare(set("sortMode", "sortSize").current, "sortSize")
        compare(set("descending", true).current, true)
        desktop.iconGrid.ready = false
        compare(set("sortMode", "").error, "invalid")
    }
}
