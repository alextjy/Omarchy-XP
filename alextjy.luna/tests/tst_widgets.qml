import QtQuick
import QtTest
import "../WidgetLayout.js" as Layout
import "../WidgetSources.js" as Sources

TestCase {
    name: "DesktopWidgets"

    function test_localSources() {
        const board = {
            preferences: {resourceAdapter: "LAN", resourceData: {cpu: 0, memory: 43, upload: 250,
                download: 100, details: {processes: ["private"]}, gpu: 19}},
            battery: {ready: true, isPresent: true, percentage: .67, timeToEmpty: 3600, timeToFull: 0},
            onBattery: true,
            player: {identity: "Radio", trackTitle: "Luna", trackArtist: "Test", isPlaying: true,
                trackArtUrl: "file:///private", next: () => fail("Playback must stay in the shell")},
            service: {updateStatus: {count: 2, report: {checkedAt: 1234, items: ["private"]}}}
        }
        const names = ["system", "network", "gpu", "battery", "media", "updates"]
        const values = Sources.values(names, board)
        compare(values.battery.percentage, 67)
        compare(values.network.upload, 250)
        compare(values.gpu.gpu, 19)
        compare(values.media.trackTitle, "Luna")
        compare(values.updates, {count: 2, checkedAt: 1234})
        compare(values.system.cpu, 0)
        verify(!("details" in values.system))
        verify(!("trackArtUrl" in values.media))
        verify(!("next" in values.media))
        compare(Object.keys(Sources.values(["media"], board)), ["media"])
        const feed = {jobs: {value: 7}}
        const snapshot = Sources.merge(feed, names, true, values)
        compare(snapshot.jobs.value, 7)
        compare(snapshot.system.value.memory, 43)
        const disabled = Sources.merge(feed, names, false, values)
        compare(disabled.system, {disabled: true})
        compare(disabled.jobs.value, 7)
        board.player = null
        board.battery.isPresent = false
        board.service.updateStatus = null
        const missing = Sources.merge(feed, names, true, Sources.values(names, board))
        verify(missing.media.unavailable && missing.battery.unavailable && missing.updates.unavailable)
        compare(Sources.subscriptions({template: "metrics", items: [{source: "system.gpu"}]}), ["system", "gpu"])
        compare(Sources.subscriptions({template: "music"}), ["media"])
    }

    function test_screenFallback() {
        const item = {screen: "DP-2"}
        verify(!Layout.output(item, ["DP-1", "DP-2"], "DP-1", true))
        verify(Layout.output(item, ["DP-1"], "DP-1", true))
        verify(Layout.output(item, ["DP-1", "DP-2"], "DP-2", false))
        compare(item.screen, "DP-2")
    }

    function test_manualPlacementAndAvoidance() {
        const items = [{key: "a", anchor: "top-right", size: [160, 120]},
            {key: "b", anchor: "top-right", size: [160, 120]},
            {key: "c", anchor: "center", position: [624, 16], size: [160, 120]}]
        const bounds = {width: 800, height: 600}
        const icon = {x: 624, y: 144, width: 80, height: 80}
        const layout = Layout.arrange(items, bounds, [icon], 1, 8)
        compare(layout.c.x, 624)
        compare(layout.c.y, 16)
        verify(!Layout.overlaps(layout.a, layout.b, 0))
        verify(!Layout.overlaps(layout.a, layout.c, 0))
        verify(!Layout.overlaps(layout.b, icon, 0))
        const smaller = Layout.arrange(items, {width: 240, height: 180}, [], 1.5, 12)
        compare(smaller.c.x, 0)
        compare(items[2].position, [624, 16])
        compare(Layout.arrange(items, bounds, [icon], 1, 8), layout)
    }

    function test_anchorOrder() {
        const items = Array.from({length: 8}, (_, i) => ({key: "w" + i, anchor: "top-right", size: [160, 120]}))
        const layout = Layout.arrange(items, {width: 800, height: 600}, [], 1, 8)
        compare(layout.w0.x, 624)
        compare(layout.w0.y, 16)
        for (const [key, rect] of Object.entries(layout)) {
            for (const [other, point] of Object.entries(layout))
                if (key !== other) verify(!Layout.overlaps(rect, point, 0))
        }
    }
}
