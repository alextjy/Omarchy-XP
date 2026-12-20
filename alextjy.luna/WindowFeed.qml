import QtQuick
import "PreviewWindows.js" as Previews

// Load the native module only for visible previews. A missing module or
// unavailable capture protocol leaves the application's icon in place.
Loader {
    id: feed
    required property var client
    readonly property string identifier: client?.lastIpcObject?.stableId ?? ""
    readonly property size sourceSize: item?.sourceSize ?? Qt.size(0, 0)
    readonly property bool hasContent: sourceSize.width > 0
    readonly property string suspendedId: hasContent && !client?.workspace?.active && /^[a-f0-9]+$/.test(identifier)
        ? identifier : ""
    onSuspendedIdChanged: Previews.update(feed, suspendedId)
    Component.onDestruction: Previews.update(feed, "")
    // Qt resolves native plugins relative to a filesystem URL.
    source: identifier ? Qt.resolvedUrl("capture/Feed.qml").toString().replace(/^qs:/, "file:") : ""
}
