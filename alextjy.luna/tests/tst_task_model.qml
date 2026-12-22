import QtTest
import ".." as Luna
import "../TaskModel.js" as TaskModel

TestCase {
    name: "TaskModel"

    Luna.OverviewSession { id: overview }
    SignalSpy { id: activations; target: overview; signalName: "activate" }

    function cleanup() {
        overview.dismiss()
        overview.mapped = false
        activations.clear()
    }

    function test_shortcutBeforeReveal() {
        overview.begin(true)
        verify(overview.held && !overview.shown)
        overview.accept("first", 1)
        overview.accept("duplicate", 2)
        wait(100)
        verify(!overview.active)
        compare(activations.count, 1)
        compare(Array.from(activations.signalArguments[0]), ["first", 1])
    }

    function test_acceptWaitsForLayerClose() {
        overview.begin(true)
        tryCompare(overview, "shown", true)
        verify(overview.held)
        overview.mapped = true
        overview.accept("second", 2)
        verify(!overview.active)
        compare(activations.count, 0)
        overview.mapped = false
        compare(activations.count, 1)
        compare(Array.from(activations.signalArguments[0]), ["second", 2])
    }

    function test_reopenAndCancelInvalidatePendingActivation() {
        overview.begin(false)
        verify(overview.shown && !overview.held)
        overview.mapped = true
        overview.accept("old", 2)
        overview.begin(true)
        overview.mapped = false
        verify(overview.held)
        overview.dismiss()
        wait(100)
        verify(!overview.active)
        overview.begin(false)
        overview.mapped = true
        overview.accept(null, 3)
        overview.dismiss()
        overview.mapped = false
        compare(activations.count, 0)
    }

    function test_offscreenViewer() {
        const monitor = {activeWorkspace: {id: 1}, lastIpcObject: {dpmsStatus: true}}
        const client = {monitor, workspace: {id: 1}, lastIpcObject: {pinned: false}}
        verify(!TaskModel.offscreen(null))
        verify(!TaskModel.offscreen({client}))
        verify(TaskModel.offscreen({client, minimized: true}))
        monitor.activeWorkspace.id = 2
        verify(TaskModel.offscreen({client}))
        client.lastIpcObject.pinned = true
        verify(!TaskModel.offscreen({client}))
        client.lastIpcObject.pinned = false
        client.workspace.id = -2
        verify(!TaskModel.offscreen({client}))
        monitor.lastIpcObject.dpmsStatus = false
        verify(TaskModel.offscreen({client}))
    }

    function test_refreshKeepsOrderAndRestoreTargets() {
        const first = {}, second = {}, dialog = {parent: first}, minimized = {parent: first}, other = {}
        const current = {id: 3, name: "3"}
        const hidden = {id: -2, name: "special:minimized"}
        const clients = [
            {wayland: first, address: "0xbb", workspace: current},
            {wayland: second, address: "0xaa", workspace: current},
            {wayland: dialog, address: "0xdd", workspace: current},
            {wayland: minimized, address: "0xcc", workspace: hidden, lastIpcObject: {
                tags: ["custom", "omarchy-minimized-from-bad", "omarchy-minimized-from-2", "omarchy-minimized-from-4"]
            }}
        ]
        const windows = [first, second, dialog, minimized, other]
        const tasks = TaskModel.ordered(windows, clients)
        compare(TaskModel.ordered(windows.slice().reverse(), clients), tasks)
        compare(tasks.map(task => task.key), ["0xcc", "0xaa", "0xbb", other])
        compare(tasks[0].workspace, 2)
        verify(tasks[0].minimized)
        compare(TaskModel.restoreTags(tasks[0].client), ["omarchy-minimized-from-2", "omarchy-minimized-from-4"])
        compare(tasks[3].workspace, Number.MAX_SAFE_INTEGER)

        const spaces = TaskModel.spaces([current, hidden, {id: 1, name: "1"}], tasks)
        compare(spaces.map(space => space.id), [1, 2, 3])
        compare(spaces[0].tasks, [])
        compare(spaces[1].tasks, [tasks[0]])
        compare(spaces[2].tasks, [tasks[1], tasks[2]])
    }

    function test_refreshWhileAnAddressIsPending() {
        const first = {}, second = {}, pending = {}
        const workspace = {id: 2, name: "2"}
        const clients = [
            {wayland: first, workspace, address: "0xaa"},
            {wayland: second, workspace, address: "0xbb"},
            {wayland: pending, workspace}
        ]
        for (const windows of [[second, pending, first], [pending, first, second], [first, second, pending]]) {
            const tasks = TaskModel.ordered(windows, clients)
            verify(tasks[0].window === first)
            verify(tasks[1].window === second)
            verify(tasks[2].window === pending)
        }
    }

    function test_overviewSelectionDuringRefresh() {
        const workspace = {id: 2, name: "2"}
        const tasks = [
            {key: "pending", client: {workspace}},
            {key: "recent", client: {workspace, lastIpcObject: {focusHistoryID: 1}}},
            {key: "older", client: {workspace, lastIpcObject: {focusHistoryID: 3}}}
        ]
        const windows = TaskModel.spaces([{id: 1, name: "1"}, workspace], tasks)[1].tasks
        compare(TaskModel.windowIndex(windows, "gone"), 1)
        compare(TaskModel.windowIndex(windows, "pending"), 0)
        tasks[0].window = {activated: true}
        compare(TaskModel.windowIndex(windows, null), 0)
    }

    function test_overviewSelectionAfterRemoval() {
        const tasks = [
            {key: "a", minimized: true},
            {key: "b", window: {activated: true}, client: {lastIpcObject: {focusHistoryID: 4}}},
            {key: "c", client: {lastIpcObject: {focusHistoryID: 1}}}
        ]
        compare(TaskModel.windowIndex(tasks, "a"), 0)
        compare(TaskModel.windowIndex(tasks, "gone"), 1)
        tasks[1].window.activated = false
        compare(TaskModel.windowIndex(tasks, null), 2)
        compare(TaskModel.windowIndex([tasks[0]], null), 0)
        compare(TaskModel.windowIndex([], null), -1)
    }

    function test_reorderOccupiedWorkspacesOnly() {
        const groups = [2, 5, 8, 10, Number.MAX_SAFE_INTEGER].map(id => ({id}))
        compare(TaskModel.reorderSpan(groups, 5, 10), [5, 8, 10])
        compare(TaskModel.reorderSpan(groups, 8, 2), [8, 5, 2])
        compare(TaskModel.reorderSpan(groups, 2, 2), [])
        compare(TaskModel.reorderSpan(groups, 2, 6), [])
        compare(TaskModel.reorderSpan(groups, 2, Number.MAX_SAFE_INTEGER), [])
        compare(TaskModel.reorderSpan([{id: 1}, {id: 1.5}, {id: 2}], 1, 2), [])
    }

    function test_nativeAddresses() {
        const pending = {}, known = {}
        const workspace = {id: 1, name: "1"}
        const tasks = TaskModel.ordered([known, pending], [
            {wayland: pending, workspace}, {wayland: known, workspace, address: "0xab12"}
        ])
        verify(tasks[1].key === pending)
        compare(TaskModel.addressOf(tasks[1].client), "")
        compare(TaskModel.addressOf({address: "0xaaBB"}), "aaBB")
        compare(TaskModel.addressOf({address: "ab12"}), "ab12")
        compare(TaskModel.addressOf({address: "0xab,12"}), "")
        compare(TaskModel.addressOf(null), "")
    }
}
