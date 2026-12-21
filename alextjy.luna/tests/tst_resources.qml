import QtTest
import ".." as Luna
import "../ResourceStats.js" as Stats

TestCase {
    name: "ResourceStats"

    readonly property var numbers: ({formatNumber: (value, digits) => value.toFixed(digits ?? 0)})
    readonly property var strings: ({t: id => id === "resource.ram" ? "RAM" : "Free"})

    Luna.ResourceSnapshot { id: viewer; latest: ({}) }

    function test_pauseUntilDetailedReply() {
        viewer.latest = {time: 1}
        viewer.togglePause()
        compare(viewer.phase, "live")
        viewer.latest = {time: 2, details: {processes: [{pid: 10}]}}
        viewer.togglePause()
        viewer.latest = {time: 3, details: {processes: []}}
        compare(viewer.phase, "paused")
        compare(viewer.reading.time, 2)
        viewer.togglePause()
        viewer.latest = {time: 4}
        compare(viewer.phase, "resuming")
        compare(viewer.reading.details.processes[0].pid, 10)
        viewer.togglePause()
        viewer.latest = {time: 5, details: {}}
        compare(viewer.reading.time, 2)
        viewer.togglePause()
        viewer.latest = {time: 6, details: {}}
        compare(viewer.phase, "live")
        compare(viewer.reading.time, 6)
        viewer.togglePause()
        viewer.togglePause()
        viewer.latest = {}
        compare(viewer.phase, "live")
        compare(viewer.reading, {})
    }

    function test_preferences() {
        const defaults = Stats.normalize()
        compare(defaults.items, ["upload", "download", "cpu", "memory"])
        compare(defaults.app, "viewer")
        compare(Stats.normalize({app: "viewer"}).app, "viewer")
        compare(Stats.normalize({app: "btop"}).app, "btop")
        const saved = Stats.normalize({
            order: ["cpu", "old", "cpu"], items: ["missing", "cpu", "cpu"],
            interval: -1, graph: "bad", app: "app:viewer"
        })
        compare(saved.order[0], "cpu")
        compare(saved.order.length, Stats.metrics.length)
        compare(saved.items, ["cpu"])
        compare(saved.interval, 1000)
        compare(saved.graph, "none")
        compare(saved.app, "app:viewer")
        compare(Stats.normalize({app: ""}).app, "")
        compare(Stats.normalize({app: "app:/path"}).app, "viewer")
        compare(Stats.normalize({items: []}).items, defaults.items)
    }

    function test_units() {
        const data = {download: 125000, read: 1024, memory: 75, memoryTotal: 8192, memoryUsed: 6144}
        const options = Stats.normalize({unit: "bit", memory: "available"})
        compare(Stats.format("download", data, options, numbers), "1.00 Mb/s")
        compare(Stats.format("read", data, options, numbers), "1.00 KB/s")
        compare(Stats.format("memory", data, options, numbers), "2.00 KB")
        compare(Stats.graphValue("memory", data, options.memory), 25)
        compare(Stats.format("gpu", data, options, numbers), "--")
        compare(Stats.size(0, numbers), "0 B")
        compare(Stats.size(99.99 * 1024, numbers), "100 KB")
    }

    function test_history_tracks_adapter_and_gaps() {
        const history = [
            {cpu: 55, links: {eth0: {upload: 60}}},
            {cpu: 20, links: {eth0: {upload: 0}, wlan0: {upload: 8}}}
        ]
        compare(Stats.series("cpu", history, "eth0"), [55, 20])
        compare(Stats.series("upload", history, "eth0"), [60, 0])
        compare(Stats.series("upload", history, "wlan0"), [undefined, 8])
        compare(Stats.series("upload", [{}], "wlan0"), [undefined])
        compare(Stats.summary([null, 30, undefined, 60, 0]), {average: 30, peak: 60})
        compare(Stats.summary([undefined, null]), {})
        const points = [{time: 1000}, {time: 2000}, {time: 15000}]
        compare(Stats.sampleAt(points, 15000, 1000), 2)
        compare(Stats.sampleAt(points, 1400, 1000), 0)
        compare(Stats.sampleAt(points, 1700, 1000), 1)
        compare(Stats.sampleAt(points, 8000, 1000), -1)
        compare(Stats.sampleAt([], 8000, 1000), -1)
    }

    function test_load_highlights() {
        compare(Stats.loadColor("cpu", 69), "")
        compare(Stats.loadColor("gpu", 70), Stats.amber)
        compare(Stats.loadColor("memory", 90), Stats.red)
        compare(Stats.loadColor("temperature", 79), "")
        compare(Stats.loadColor("gpuTemperature", 80), Stats.amber)
        compare(Stats.loadColor("battery", 100), "")
        compare(Stats.loadColor("cpu", null), "")
        compare(Stats.processColor("memory", 150, 4, 1000), Stats.red)
        compare(Stats.processColor("memory", 150, 4, 0), "")
        compare(Stats.processColor("cpu", 6.25, 16), Stats.red)
        compare(Stats.processColor("cpu", 6.25, 8), Stats.amber)
        compare(Stats.processColor("cpu", 6.25, 4), "")
        compare(Stats.processColor("read", 10 * 1024 * 1024), Stats.amber)
        compare(Stats.processColor("write", 100 * 1024 * 1024), Stats.red)
    }

    function test_shared_history() {
        const history = []
        const sample = {cpu: 15, details: {processes: [{pid: 1}]}}
        for (let i = 0; i <= 130; ++i)
            Stats.record(history, Object.assign({time: i * 500}, sample), false)
        compare(history.length, 121)
        compare(history[0].cpu, 15)
        verify(!history[0].details)
        compare(sample.details.processes[0].pid, 1)
        for (let t = 66000; t <= 1000000; t += 1000) Stats.record(history, {time: t}, true)
        compare(history[0].time, 100000)
        Stats.record(history, {time: 1001000}, false)
        compare(history[0].time, 941000)
    }

    function test_process_sort_search_and_group() {
        const items = [
            {name: "Browser", pid: 1, user: "sam", start: 4, memory: 12, cpu: 0.1},
            {name: "Browser", pid: 2, user: "sam", start: 5, memory: 30, cpu: 0.2},
            {name: "Browser", pid: 3, user: "other", start: 6, memory: 90}
        ]
        const grouped = Stats.processRows(items, "broW", true, "cpu", true)
        compare(grouped.length, 2)
        compare(grouped[0].count, 2)
        compare(grouped[0].memory, 42)
        compare(grouped[0].cpu, 0.3)
        compare(grouped[0].read, undefined)
        compare(Stats.processRows(items, "SAM", false, "memory", true)[0].pid, 2)
        compare(Stats.processRows(items, "3", false, "pid", true).length, 1)
        compare(Stats.processRows(items, "", false, "cpu", false)[2].pid, 3)
        verify(Stats.processId(items[0]) !== Stats.processId({pid: 1, start: 7}))
        compare(items[0].memory, 12)
    }

    function test_process_selection_follows_new_rank_until_exit() {
        const first = {pid: 41, start: 820, cpu: 48}
        const next = {pid: 41, start: 820, cpu: 4}
        const other = {pid: 17, start: 200, cpu: 12}
        const identity = Stats.processId(first)
        compare(Stats.processSelection([first, other], identity), {index: 0, row: first})
        compare(Stats.processSelection([other, next], identity), {index: 1, row: next})
        compare(Stats.processSelection([other, {pid: 41, start: 990}], identity), {index: -1, row: null})
    }

    function test_group_cpu_stays_within_machine_capacity() {
        // Six fully occupied cores, each rounded to 16.7% by the sampler.
        const workers = []
        for (let pid = 1; pid <= 6; ++pid)
            workers.push({name: "worker", user: "sam", pid, cpu: 16.7})
        const rows = Stats.processRows(workers, "", true, "cpu", true)
        compare(rows[0].count, 6)
        compare(rows[0].cpu, 100)
        compare(workers[0].cpu, 16.7)
    }

    function test_scopes_and_columns() {
        const rows = [
            {name:"x", user:"sam", pid:1, mine:true, seconds:3, virtual:20, readBytes:5, write:0},
            {name:"x", user:"sam", pid:2, mine:true, seconds:2, virtual:40, readBytes:8, write:4},
            {name:"y", user:"root", pid:3, mine:false, cpu:4, seconds:8}
        ]
        const mine = Stats.processRows(rows, "", true, "seconds", true, "mine")
        compare(mine.length, 1)
        compare(mine[0].readBytes, 13)
        compare(mine[0].virtual, 60)
        compare(mine[0].seconds, 5)
        compare(Stats.processRows(rows, "", false, "seconds", true, "active").map(row => row.pid), [3, 2])
        compare(Stats.processRows(rows, "sam", false, "cpu", true, "others").length, 0)
        compare(Stats.processRows(rows, "", false, "cpu", true, "others")[0].user, "root")
        verify(Stats.processColumns(420, false, false, "seconds").includes("seconds"))
        compare(Stats.processColumns(380, true, true, "read"), ["name", "count", "read", "write"])
        verify(Stats.processColumns(850, false, false, "cpu").includes("write"))
    }

    function test_tray_expansion() {
        const options = Stats.normalize({horizontal: true})
        function columns(width) {
            return Stats.columns(options, width, 1, text => text.length, strings)
        }
        compare(columns(80).length, 4)
        const two = columns(22)
        compare(two.length, 2)
        compare(two[0].cells.map(cell => cell.id), ["upload", "download"])
        compare(two[1].cells.map(cell => cell.id), ["cpu", "memory"])
        const odd = columns(18)
        compare(odd[1].stacked, true)
        compare(odd[1].cells[0].id, "cpu")
        compare(columns(10)[0].stacked, true)
        compare(columns(8).length, 0)
    }
}
