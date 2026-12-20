.pragma library
.import Quickshell.Hyprland 0.1 as Ipc

// A single update per event loop covers both strips and every monitor.
var visible = new Map()

function update(feed, id) {
    if (id) visible.set(feed, id)
    else if (!visible.delete(feed)) return
    Qt.callLater(publish)
}

function publish() {
    const entries = Array.from(new Set(visible.values()), id => '["' + id + '"]=true')
    Ipc.Hyprland.dispatch("function() if hl.plugin.luna and hl.plugin.luna.previews then hl.plugin.luna.previews({"
        + entries.join(",") + "}) end end")
}
