import QtQuick
import Quickshell
import qs.Commons

Image {
    required property var entry
    required property var appLibrary
    property string appId: ""
    height: width
    fillMode: Image.PreserveAspectFit
    mipmap: true
    source: {
        const id = appId || entry?.id
        if (id === "luna-settings") return Qt.resolvedUrl("art/appearance.png")
        if (id === "luna-resources") return Qt.resolvedUrl("art/resources.png")
        if (id === "luna-files") return Qt.resolvedUrl("files/art/computer.png")
        if (id === "luna-updates") return Qt.resolvedUrl("art/updates.png")
        if (id === "luna-clamav") return Qt.resolvedUrl("files/art/clamav.png")
        if (id === "luna-mihomo") return Qt.resolvedUrl("files/art/broadband-sm.png")
        if (id === "luna-tailscale") return Qt.resolvedUrl("files/art/network-places-sm.png")
        const name = entry?.icon || appId
        if (name.startsWith("/")) return Util.fileUrl(name)
        if (name.startsWith("file://")) return name
        // Wait for the new index before changing the URL. The old themed
        // links have already been removed when icons.revision first fires.
        const indexed = appLibrary?.iconIndex?.[name]
        if (typeof indexed === "string") return Util.fileUrl(indexed)
        return Quickshell.iconPath(name, true) || Qt.resolvedUrl("art/app.png")
    }
}
