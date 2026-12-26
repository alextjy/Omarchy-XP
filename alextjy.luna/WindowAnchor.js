.pragma library
.import Quickshell.Hyprland 0.1 as Ipc

// Both panels fill the usable area. Keep the rectangle in layer-local
// logical units until the compositor resolves the output and its insets.
function report(screen, bounds, appId = "") {
    if (!screen || !/^[A-Za-z0-9_.:-]+$/.test(screen.name) || !bounds) return
    const rect = [bounds.x, bounds.y, bounds.width, bounds.height]
    if (!rect.every(Number.isFinite) || bounds.width <= 0 || bounds.height <= 0) return
    const id = /^[A-Za-z0-9_.+@:-]{1,256}$/.test(appId) ? appId : ""
    Ipc.Hyprland.dispatch('function() if hl.plugin.luna and hl.plugin.luna.anchor then hl.plugin.luna.anchor("'
        + screen.name + '",' + rect.join(",") + ',"' + id + '") end end')
}

function desktop(screen, grid, item) {
    if (!grid?.showing) return
    const bounds = grid.iconBounds(item.key)
    if (!bounds || bounds.x >= screen.width || bounds.x + bounds.width <= 0) return
    const app = item.entry
    const target = {"network:///": "luna-tailscale", "broadband:///": "luna-mihomo", "trash:///": "luna-files"}
    report(screen, bounds, app?.startupClass || app?.id || target[item.system] || "")
}
