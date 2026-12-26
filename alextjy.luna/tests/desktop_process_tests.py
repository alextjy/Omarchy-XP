"""Exercise desktop helper lifetimes in a private Quickshell session."""
from pathlib import Path
import shutil

from quickshell_test import QuickshellTest


class DesktopProcessTests(QuickshellTest):
    def setUp(self):
        super().setUp()
        self.stage("DesktopLocations.qml", "Artwork.js", "DesktopFiles.qml")

    def test_watch_retry_and_primary_handoff(self):
        explorer = self.home / ".local/state/omarchy/luna-files/luna-files"
        explorer.parent.mkdir(parents=True)
        explorer.write_text("""#!/bin/sh
if [ ! -e "$HOME/attempt" ]; then
    touch "$HOME/attempt"
    exit 1
fi
echo '{"favorites":[],"full":true}'
exec sleep 15
""")
        explorer.chmod(0o700)

        log = self.launch("""import QtQuick
import Quickshell
import Quickshell.Io

ShellRoot {
    DesktopLocations {
        id: places
        active: true
        onFullChanged: if (full) {
            console.log("watcher recovered")
            const watcher = data.find(item => item instanceof Process && item.command.includes("--watch-desktop"))
            watcher.exited.connect(() => {
                console.log("old watcher stopped")
                Qt.quit()
            })
            active = false
        }
    }
    Timer { interval: 7000; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertIn("watcher recovered", log)
        self.assertIn("old watcher stopped", log)

    def test_watch_reactivation_ignores_retiring_process(self):
        explorer = self.home / ".local/state/omarchy/luna-files/luna-files"
        explorer.parent.mkdir(parents=True)
        explorer.write_text("""#!/bin/sh
if [ ! -e "$HOME/attempt" ]; then
    touch "$HOME/attempt"
    trap 'exit 0' TERM
    printf '%s\\n' '{"favorites":["first"],"full":true}' '{"favorites":["retired"],"full":false}'
    sleep 0.3
    exit 0
fi
if [ ! -e "$HOME/restarted" ]; then
    touch "$HOME/restarted"
    exit 0
fi
echo '{"favorites":["current"],"full":true}'
exec sleep 15
""")
        explorer.chmod(0o700)
        log = self.launch("""import QtQuick
import Quickshell
ShellRoot {
    DesktopLocations {
        active: true
        // A clean end of the new stream still needs the retry timer.
        Component.onCompleted: data.find(item => item instanceof Timer).interval = 100
        onFavoritesChanged: {
            console.log("received", favorites.join())
            if (favorites[0] === "first") {
                active = false
                active = true
            } else if (favorites[0] === "current") {
                active = false
                Qt.quit()
            }
        }
    }
    Timer { interval: 2000; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertIn("received first", log)
        self.assertNotIn("received retired", log)
        self.assertIn("received current", log)

    def test_clipboard_changes_during_first_read(self):
        (self.shell / "desktop-files").write_text("""from pathlib import Path
import json
import time
attempt = Path.home() / "requests"
with attempt.open("a") as log:
    print("read", file=log)
count = len(attempt.read_text().splitlines())
time.sleep(0.1)
print(json.dumps({"cut": ["old" if count == 1 else "latest"]}))
""")
        log = self.launch("""import QtQuick
import Quickshell
Window {
    DesktopFiles {
        id: files
        strings: ({})
        fileTypes: ({archiveExtensions: []})
        explorer: "/usr/bin/true"
        onCutPathsChanged: {
            console.log("cut", cutPaths.join())
            if (cutPaths[0] === "latest") done.restart()
        }
    }
    Component.onCompleted: Qt.callLater(() => {
        files.checkClipboard()
        Quickshell.clipboardTextChanged()
        Quickshell.clipboardTextChanged()
    })
    Timer { id: done; interval: 250; onTriggered: Qt.quit() }
    Timer { interval: 2000; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertNotIn("cut old", log)
        self.assertIn("cut latest", log)
        self.assertEqual((self.home / "requests").read_text().splitlines(), ["read", "read"])

    def test_transfer_launch_failure_cancel_and_retry(self):
        (self.shell / "desktop-files").write_text("""import sys
if sys.argv[1] == "paste":
    # The copy completed but clearing the clipboard failed.
    print('["/desk/saved"]')
    sys.exit(1)
print("{}")
""")
        explorer = self.home / "explorer"
        explorer.write_text("""#!/bin/sh
echo "$2" >> "$HOME/actions"
case "$2" in
    copy) echo '["/desk/partial"]'; exit 2 ;;
    rename) echo '["/desk/new"]' ;;
esac
""")
        explorer.chmod(0o700)
        log = self.launch("""import QtQuick
import QtTest
import Quickshell
Window {
    DesktopFiles {
        id: files
        strings: ({t: key => key})
        fileTypes: ({archiveExtensions: []})
        explorer: Quickshell.env("HOME") + "/missing"
        signal idle()
        onBusyChanged: if (!busy) idle()
        onImported: (paths, point, sources) => console.log("created", paths.join(), point.x, sources.join())
        onRenamed: (before, after) => console.log("renamed", before, after)
    }
    SignalSpy { id: changes; target: files; signalName: "idle" }
    Component.onCompleted: Qt.callLater(run)
    function run() {
        files.transfer("rename", ["/desk/lost"])
        console.log("launching", files.busy)
        changes.wait()
        console.log("failed launch", files.busy)
        files.explorer = Quickshell.env("HOME") + "/explorer"
        files.transfer("duplicate", ["/desk", "/desk/a", "/desk/b"], Qt.point(45, 10))
        files.transfer("delete", ["/desk/a"])
        changes.wait()
        files.transfer("paste", [], Qt.point(23, 15))
        changes.wait()
        files.transfer("rename", ["/desk/a"])
        changes.wait()
        console.log("finished", files.busy)
        Qt.quit()
    }
}
""")
        self.assertIn("launching true", log)
        self.assertIn("failed launch false", log)
        self.assertEqual(log.count("exec omarchy-notification-send Luna fileError"), 3, log)
        self.assertEqual((self.home / "actions").read_text().splitlines(), ["copy", "rename"])
        self.assertIn("created /desk/partial 45 /desk/a,/desk/b", log)
        self.assertIn("created /desk/saved 23", log)
        self.assertIn("renamed /desk/a /desk/new", log)
        self.assertIn("finished false", log)

    def test_refresh_discards_inflight_thumbnails(self):
        desktop = self.home / "Desktop"
        desktop.mkdir()
        (desktop / "photo.png").touch()
        explorer = self.home / "explorer"
        explorer.write_text("""#!/usr/bin/python3
import json
from pathlib import Path
import sys
import time
attempt = Path.home() / "attempt"
image = "new" if attempt.exists() else "old"
attempt.touch()
time.sleep(0.2)
print(json.dumps({"path": sys.argv[-1], "png": image}))
""")
        explorer.chmod(0o700)
        log = self.launch("""import QtQuick
import Quickshell
Window {
    DesktopFiles {
        id: files
        strings: ({})
        fileTypes: ({archiveExtensions: []})
        thumbnailsEnabled: true
        explorer: Quickshell.env("HOME") + "/explorer"
        property int attempts: 0
        onThumbnailsChanged: {
            const result = Object.values(thumbnails)[0]
            if (result === "" && ++attempts === 1) Qt.callLater(refresh)
            if (result) {
                console.log("preview", result)
                Qt.quit()
            }
        }
    }
    Timer { running: true; interval: 3000; onTriggered: Qt.quit() }
}
""")
        self.assertNotIn("base64,old", log)
        self.assertIn("preview data:image/png;base64,new", log)

    def test_thumbnail_batches_pause_and_resume_on_visibility_change(self):
        # Before mkdir returns, FolderListModel can report the working directory.
        (self.home / "unrelated.png").touch()
        mkdir = self.home / "mkdir"
        mkdir.write_text('#!/bin/sh\nsleep 0.2\nexec /usr/bin/mkdir "$@"\n')
        mkdir.chmod(0o700)
        desktop = self.home / "Desktop"
        desktop.mkdir()
        for index in range(17):
            (desktop / f"{index}.png").touch()
        log = self.launch("""import QtQuick
import Quickshell
Window {
    width: 200
    height: 200
    visible: true
    DesktopFiles {
        id: files
        visible: false
        strings: ({})
        fileTypes: ({archiveExtensions: []})
        explorer: "/usr/bin/true"
        readonly property int attempted: Object.keys(thumbnails).length
        onItemsChanged: {
            if (items.some(item => item.name === "unrelated.png")) console.log("wrong directory")
            if (items.length === 17) reveal.restart()
        }
        onAttemptedChanged: {
            if (attempted === 16 && visible) {
                visible = false
                reveal.restart()
            } else if (attempted === 17) {
                console.log("completed", visible)
                Qt.quit()
            }
        }
    }
    Timer {
        id: reveal
        interval: 300
        onTriggered: {
            console.log("paused", files.attempted)
            files.visible = true
        }
    }
    Timer { interval: 5000; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertNotIn("wrong directory", log)
        self.assertIn("paused 0", log)
        self.assertIn("paused 16", log)
        self.assertIn("completed true", log)

    def launch_icons(self, actions):
        self.stage("DesktopIcons.qml", "DesktopDrop.js", "DesktopLayout.js", "AppIcon.qml",
                   "LunaFocus.qml", "DesktopTip.qml", "LunaTip.qml", "art/app.png", "art/arrow.png",
                   "art/folder.png")
        return self.launch("""import QtQuick
import QtTest
import Quickshell
Window {
    width: 400
    height: 300
    visible: true
    TestResult { id: clock }
    TestEvent { id: input }
    SignalSpy { id: writes; target: settings; signalName: "savesChanged" }
    QtObject {
        id: settings
        property var values: ({})
        readonly property var positions: values.positions ?? {}
        property var order: []
        property bool autoArrange: false
        property bool alignToGrid: true
        property int saves: 0
        property bool fail: false
        function update(change) {
            ++saves
            if (fail) return false
            values = change
            return true
        }
    }
    DesktopIcons {
        id: icons
        anchors.fill: parent
        locations: DesktopLocations { active: false }
        preferences: settings
        appLibrary: null
        overlayKeyTarget: null
        primary: true
        showing: true
        ready: true
        items: [{key: "a", name: "A"}]
        onActivate: item => console.log("opened", item.name)
        onMenu: item => console.log("menu", item?.key ?? "desktop")
        onDropMenu: request => console.log("drop menu", request.keys.join(), request.destination?.key)
        fileModel: QtObject {
            id: files
            property bool busy: true
            property string directory: "/desk"
            property var thumbnails: ({})
            property var strings: ({t: key => key + " %1"})
            property var cutPaths: []
            function transfer(command, args) { console.log("transfer", command, args.join()) }
        }
    }
    function iconCenter(key) {
        const bounds = icons.iconBounds(key)
        return Qt.point(bounds.x + bounds.width / 2, bounds.y + bounds.height / 2)
    }
    Component.onCompleted: Qt.callLater(run)
    function run() {
""" + actions + """
        Qt.quit()
    }
}
""")

    def test_deferred_icon_positions(self):
        log = self.launch_icons("""
        let wakes = 0
        const timer = icons.data.find(item => item instanceof Timer && item.interval === 100)
        timer.triggered.connect(() => ++wakes)
        clock.wait(350)
        console.log("busy", wakes, settings.saves)
        icons.selectItems(["a"])
        input.mousePress(icons, 340, 220, Qt.LeftButton, Qt.NoModifier, 0)
        icons.items = icons.items.concat({key: "b", name: "B"})
        files.busy = false
        wakes = 0
        clock.wait(350)
        console.log("selecting", wakes, settings.saves, icons.selection.length)
        input.keyClick(Qt.Key_Escape, Qt.NoModifier, 0)
        input.mouseRelease(icons, 340, 220, Qt.LeftButton, Qt.NoModifier, 0)
        writes.wait()
        console.log("restored", icons.selection.join(), settings.saves, Object.keys(settings.positions).length)

        icons.imported(["/desk/c", "/desk/d"], Qt.point(200, 100))
        icons.items = icons.items.concat({key: "file:c", name: "C"})
        wakes = 0
        clock.wait(350)
        console.log("partial", wakes, settings.saves)
        icons.items = icons.items.concat({key: "file:d", name: "D"})
        writes.wait()
        console.log("imported", icons.selection.join(), settings.saves, settings.positions["file:c"].column)

        icons.imported(["/desk/missing"], Qt.point(1, 1))
        icons.items = icons.items.concat({key: "e", name: "E"})
        wakes = 0
        clock.wait(300)
        console.log("pending", wakes, settings.saves)
        writes.wait()
        console.log("expired", wakes, settings.saves, Object.keys(settings.positions).length)

        icons.primary = false
        icons.items = icons.items.concat({key: "f", name: "F"})
        clock.wait(200)
        icons.ready = false
        icons.primary = true
        clock.wait(200)
        console.log("waiting", settings.saves)
        settings.fail = true
        icons.ready = true
        writes.wait()
        input.mouseClick(icons, 340, 220, Qt.LeftButton, Qt.NoModifier, 0)
        clock.wait(200)
        console.log("rejected", settings.saves, Object.keys(settings.positions).length)
        icons.ready = false
        settings.fail = false
        icons.ready = true
        writes.wait()
        console.log("retried", settings.saves, Object.keys(settings.positions).length)
""")
        self.assertIn("restored a 1 2", log)
        self.assertIn("imported file:c,file:d 2 2", log)
        self.assertIn("busy 0 0", log)
        self.assertIn("selecting 0 0 0", log)
        self.assertIn("partial 0 1", log)
        self.assertIn("pending 0 2", log)
        self.assertIn("expired 1 3 5", log)
        self.assertIn("waiting 3", log)
        self.assertIn("rejected 4 5", log)
        self.assertIn("retried 5 6", log)

    def test_icon_click_drag_and_cancel(self):
        log = self.launch_icons("""
        const a = {key: "a", name: "A", path: "/desk/a"}
        const b = {key: "b", name: "B", path: "/desk/b"}
        const folder = {key: "folder", name: "Folder", path: "/desk/folder", art: "folder"}
        icons.items = [a, b, folder]
        clock.wait(80)
        const first = iconCenter("a")
        const second = iconCenter("b")
        const target = iconCenter("folder")
        input.mouseDoubleClickSequence(icons, first.x, first.y, Qt.LeftButton, Qt.NoModifier, 0)
        input.mouseClick(icons, second.x, second.y, Qt.LeftButton, Qt.ControlModifier, 0)
        input.mousePress(icons, first.x, first.y, Qt.LeftButton, Qt.NoModifier, 0)
        input.mouseMove(icons, target.x, target.y, 0, Qt.LeftButton, Qt.ControlModifier)
        input.keyClick(Qt.Key_Escape, Qt.NoModifier, 0)
        input.mouseRelease(icons, target.x, target.y, Qt.LeftButton, Qt.ControlModifier, 0)
        console.log("drag canceled", icons.selection.join())
        input.mousePress(icons, 340, 220, Qt.RightButton, Qt.NoModifier, 0)
        input.keyClick(Qt.Key_Escape, Qt.NoModifier, 0)
        input.mouseRelease(icons, 340, 220, Qt.RightButton, Qt.NoModifier, 0)
        console.log("menu canceled", icons.selection.join())
        input.keyClick(Qt.Key_Space, Qt.NoModifier, 0)
        console.log("focus restored", icons.selection.join())
        input.mouseClick(icons, first.x, first.y, Qt.LeftButton, Qt.ShiftModifier, 0)
        input.mousePress(icons, second.x, second.y, Qt.RightButton, Qt.NoModifier, 0)
        input.mouseRelease(icons, target.x, target.y, Qt.RightButton, Qt.NoModifier, 0)
        input.mousePress(icons, first.x, first.y, Qt.LeftButton, Qt.NoModifier, 0)
        input.mouseMove(icons, target.x, target.y, 0, Qt.LeftButton, Qt.NoModifier)
        icons.imported(["/desk/new"], Qt.point(-1, -1))
        icons.items = [a, b, folder, {key: "file:new", name: "New", path: "/desk/new"}]
        clock.wait(50)
        input.mouseRelease(icons, target.x, target.y, Qt.LeftButton, Qt.ControlModifier, 0)
        console.log("after import", icons.selection.join())
""")
        self.assertEqual(log.count("opened A"), 1, log)
        self.assertIn("drag canceled a,b", log)
        self.assertNotIn("menu desktop", log)
        self.assertIn("menu canceled a,b", log)
        self.assertIn("focus restored b", log)
        self.assertIn("drop menu b,a folder", log)
        self.assertEqual(log.count("transfer "), 1, log)
        self.assertIn("transfer duplicate /desk/folder,/desk/a,/desk/b", log)
        self.assertIn("after import a,b", log)

    def test_second_button_aborts_drag_before_next_menu(self):
        log = self.launch_icons("""
        icons.items = [{key: "a", name: "A", path: "/desk/a"}, {key: "b", name: "B"}]
        icons.selectItems(["b"])
        clock.wait(80)
        const first = iconCenter("a")
        const empty = Qt.point(first.x + icons.cellWidth, first.y)
        input.mousePress(icons, first.x, first.y, Qt.LeftButton, Qt.NoModifier, 0)
        input.mouseMove(icons, empty.x, empty.y, 0, Qt.LeftButton, Qt.ControlModifier)
        input.mousePress(icons, empty.x, empty.y, Qt.RightButton, Qt.NoModifier, 0)
        input.mouseRelease(icons, empty.x, empty.y, Qt.RightButton, Qt.NoModifier, 0)
        input.mouseRelease(icons, empty.x, empty.y, Qt.LeftButton, Qt.NoModifier, 0)
        console.log("restored", icons.selection.join())
        input.mouseClick(icons, first.x, first.y, Qt.RightButton, Qt.NoModifier, 0)
""")
        self.assertIn("restored b", log)
        self.assertNotIn("transfer ", log)
        self.assertIn("menu a", log)
        self.assertNotIn("drop menu", log)

    def test_selection_snapshot_loses_removed_items(self):
        log = self.launch_icons("""
        const a = {key: "a", name: "A"}
        const b = {key: "b", name: "B"}
        icons.items = [a, b]
        clock.wait(80)
        const first = iconCenter("a")
        icons.selectItems(["a", "b"])
        input.mousePress(icons, first.x, first.y, Qt.LeftButton, Qt.ControlModifier, 0)
        icons.items = [a]
        input.mouseRelease(icons, first.x, first.y, Qt.LeftButton, Qt.ControlModifier, 0)
        console.log("click remaining", icons.selection.length)
        icons.items = [a, b]
        icons.selectItems(["a", "b"])
        input.mousePress(icons, 340, 220, Qt.LeftButton, Qt.ControlModifier, 0)
        icons.items = [a]
        input.mouseRelease(icons, 20, 5, Qt.LeftButton, Qt.ControlModifier, 0)
        console.log("band remaining", icons.selection.length)
        icons.items = [a, b]
        icons.selectItems(["b"])
        input.mousePress(icons, first.x, first.y, Qt.LeftButton, Qt.NoModifier, 0)
        icons.items = [b]
        input.mouseRelease(icons, first.x, first.y, Qt.LeftButton, Qt.NoModifier, 0)
        console.log("lost anchor", icons.selection.join())
        icons.showing = false
        icons.imported(["/desk/new"], Qt.point(-1, -1))
        icons.items = [b, {key: "file:new", name: "New"}]
        clock.wait(50)
        icons.showing = true
        console.log("revealed", icons.selection.length, !icons.incoming)
""")
        self.assertIn("click remaining 0", log)
        self.assertIn("band remaining 0", log)
        self.assertIn("lost anchor b", log)
        self.assertIn("revealed 0 true", log)

    def test_wallpaper_replaces_pending_requests(self):
        self.stage("Wallpaper.qml", "wallpaper/Scene.qml")
        (self.shell / "wallpaper/identify").write_text("""echo "$1" >> "$HOME/requests"
case "$1" in
    slow) sleep 0.45 ;;
    final)
        if [ -e "$HOME/seen" ]; then exit 0; fi
        touch "$HOME/seen" ;;
    broken) printf partial; exit 1 ;;
    empty) exit 0 ;;
esac
printf %s "$1"
""")
        # Keep the window unmapped. Qt still reports the renderer capability
        # used by Wallpaper, without requiring a physical output or a GPU.
        log = self.launch("""import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
Window {
    TestResult { id: clock }
    QtObject {
        id: service
        property bool ready: true
        property bool suspended: false
        property int reloadVersion: 0
        property string incomingBackground: ""
        property var displayedBackground: "slow"
    }
    Wallpaper {
        id: paper
        background: service
        output: null
        covered: false
        preferences: QtObject { function animateWallpaper() { return true } }
        onPathChanged: if (path) console.log("published", path)
    }
    SignalSpy { id: started; signalName: "started" }
    SignalSpy { id: published; target: paper; signalName: "pathChanged" }
    Component.onCompleted: Qt.callLater(run)
    function run() {
        let wakes = 0
        const probe = paper.data.find(item => item instanceof Timer && item.interval === 30)
        probe.triggered.connect(() => ++wakes)
        started.target = paper.data.find(item => item instanceof Process)
        started.wait()
        console.log("started", started.target.running)
        service.displayedBackground = "intermediate"
        service.displayedBackground = "slow"
        service.displayedBackground = "final"
        published.wait()
        console.log("latest", paper.path, wakes)
        // The shell detected replaced contents under the same filename.
        service.reloadVersion++
        clock.wait(180)
        console.log("rechecked", !paper.path)
        service.displayedBackground = "broken"
        clock.wait(180)
        service.displayedBackground = "empty"
        clock.wait(180)
        service.displayedBackground = "beforeHide"
        paper.visible = false
        clock.wait(180)
        service.displayedBackground = "whileHidden"
        paper.covered = true
        paper.visible = true
        clock.wait(180)
        // Another window covers the desktop after identify has started.
        started.target.started.connect(() => { paper.covered = true })
        paper.covered = false
        clock.wait(180)
        console.log("awaiting reveal", paper.covered, !paper.path)
        paper.covered = false
        clock.wait(180)
        console.log("restored", paper.path)
        service.displayedBackground = null
        clock.wait(180)
        console.log("cleared", !paper.path)
        Qt.quit()
    }
}
""", QT_QUICK_BACKEND="rhi", QSG_RHI_BACKEND="opengl")
        self.assertIn("started true", log)
        self.assertIn("latest final 2", log)
        self.assertIn("rechecked true", log)
        self.assertIn("awaiting reveal true true", log)
        self.assertIn("restored whileHidden", log)
        self.assertIn("cleared true", log)
        self.assertNotIn("published slow", log)
        self.assertNotIn("published partial", log)
        self.assertEqual((self.home / "requests").read_text().splitlines(),
                         ["slow", "final", "final", "broken", "empty", "whileHidden"])

    def test_wallpaper_link_recovers_after_launch_failure(self):
        self.stage("Wallpaper.qml", "wallpaper/Scene.qml", "wallpaper/identify", "wallpaper/images.sha256")
        current = self.home / ".local/state/omarchy/current"
        current.mkdir(parents=True)
        for name in ("01-bliss.webp", "07-azul.webp"):
            shutil.copyfile(Path(__file__).resolve().parents[2] / "backgrounds" / name, self.home / name)
        (current / "background").symlink_to(self.home / "01-bliss.webp")
        log = self.launch("""import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
Window {
    TestResult { id: clock }
    Wallpaper {
        id: paper
        output: null
        covered: false
        preferences: QtObject { function animateWallpaper() { return true } }
        onSelectionSettled: photo => console.log("settled", sceneName)
    }
    SignalSpy { id: settled; target: paper; signalName: "selectionSettled" }
    Process {
        id: replace
        command: ["ln", "-sfn", Quickshell.env("HOME") + "/07-azul.webp", paper.directory + "/background"]
    }
    Component.onCompleted: Qt.callLater(run)
    function run() {
        const worker = paper.data.find(item => item instanceof Process)
        const watcher = paper.data.find(item => item instanceof FileView)
        const original = Array.from(worker.command)
        settled.wait()
        worker.command = [Quickshell.env("HOME") + "/missing"]
        watcher.fileChanged()
        clock.wait(200)
        console.log("failed", !worker.running, !paper.path)
        worker.command = original
        watcher.fileChanged()
        clock.wait(200)
        replace.running = true
        settled.wait()
        console.log("current", paper.sceneName)
        Qt.quit()
    }
}
""", QT_QUICK_BACKEND="rhi", QSG_RHI_BACKEND="opengl")
        self.assertEqual(log.count("settled bliss"), 1, log)
        self.assertIn("failed true true", log)
        self.assertEqual(log.count("settled azul"), 1, log)
        self.assertIn("current azul", log)
