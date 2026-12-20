import QtTest
import "../HotCornerOptions.js" as Corners

TestCase {
    name: "HotCornerOptions"

    function test_legacySettings() {
        for (const saved of [undefined, null, false, [], {}, {delay: "150"}]) {
            const options = Corners.normalize(saved)
            compare(options.delay, 350)
            for (const corner of Corners.corners) compare(options[corner], "disabled")
        }
    }

    function test_invalidActionDoesNotReachLua() {
        const saved = {
            edgeTopLeft: "openStart", edgeTopRight: "expose",
            edgeBottomLeft: "closeApp", edgeBottomRight: ["showDesktop"], delay: 10
        }
        compare(Corners.luaTable(Corners.normalize(saved)),
            '{delay=350,edgeTopLeft="openStart",edgeTopRight="expose",edgeBottomLeft="disabled",edgeBottomRight="disabled"}')
    }

    function test_supportedActionsAndDelays() {
        for (const corner of Corners.corners) {
            for (const action of Corners.actions)
                compare(Corners.normalize({[corner]: action})[corner], action)
        }
        for (const delay of Corners.delays) compare(Corners.normalize({delay}).delay, delay)
    }
}
