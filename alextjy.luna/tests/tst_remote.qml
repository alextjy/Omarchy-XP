import QtTest
import QtQuick
import ".." as Luna

TestCase {
    name: "PhoneRemote"
    QtObject {
        id: tasks
        property var liveOrder: []
        property var focused
        function entryFor(window) { return {name: "Editor"} }
        function switchTo(row) { focused = row.window }
    }
    QtObject {
        id: desktop
        property var iconGrid: ({ready: true})
        property var shortcuts: ["notes", "luna:trash", "luna:file:note", "missing"]
        property var icons: [
            {key: "app:notes", name: "Notes", entry: {id: "notes"}},
            {key: "app:luna:trash", alias: "luna:trash"},
            {key: "app:luna:file:note", link: "/note"},
            {key: "file:not-a-pin", entry: {id: "not-a-pin"}},
            {key: "computer", system: "computer:///"}
        ]
        property var launched
        function activate(icon) { launched = icon.entry.id }
    }
    Luna.RemoteControl {
        id: remote
        locked: false
        output: "test"
        taskbar: tasks
        desktopView: desktop
    }
    function test_recheckShortcuts() {
        compare(remote.run("list").apps.map(row => row.id), ["notes"])
        compare(remote.run("launch", {id: "notes"}).requested, "launch")
        compare(desktop.launched, "notes")
        const old = desktop.shortcuts
        desktop.shortcuts = []
        compare(remote.run("launch", {id: "notes"}).error, "conflict")
        desktop.shortcuts = old
        compare(remote.run("launch", {id: "luna:file:note"}).error, "conflict")
    }
    function test_windowIdentity() {
        function row() {
            return {key: "0x123", window: {title: "Same", activated: false}, workspace: 2, minimized: true}
        }
        const a = row(), b = row()
        tasks.liveOrder = [a, b]
        const list = remote.run("list").windows
        verify(list[0].id !== list[1].id)
        a.client = {lastIpcObject: {stableId: 123}}
        tasks.liveOrder = [b, a]
        compare(remote.run("list").windows[1].id, list[0].id)
        compare(remote.run("focus", {id: list[0].id}).requested, "focus")
        compare(tasks.focused, a.window)
        tasks.liveOrder = [b, row()]
        compare(remote.run("focus", {id: list[0].id}).error, "conflict")
    }
    function test_scope() {
        compare(remote.run("start", {confirm: false}).error, "permission")
        compare(remote.run("view", {enabled: true}).error, "unavailable")
        remote.locked = true
        compare(remote.run("list").error, "locked")
        remote.locked = false
    }
    function test_modelUnavailable() {
        desktop.iconGrid = {ready: false}
        compare(remote.run("list").error, "unavailable")
        compare(remote.run("launch", {id: "notes"}).error, "unavailable")
        desktop.iconGrid = {ready: true}
    }
}
