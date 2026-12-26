pragma ComponentBehavior: Bound
import QtQuick
import "Tokens.js" as K1

// sourceBounds is in the parent item's coordinates. Set it before opening
// and keep it until the return trip ends. An unknown source skips the zoom.
Loader {
    id: window
    property QtObject metrics: Theme
    property rect sourceBounds: Qt.rect(0, 0, 0, 0)
    required property bool opened
    property bool suspended: false
    property bool minimized: false
    readonly property bool anchored: sourceBounds.width > 0 && sourceBounds.height > 0
    readonly property real fraction: motion.progress
    readonly property real fit: width && height
        ? Math.min(1, sourceBounds.width / width, sourceBounds.height / height) : 1
    readonly property point center: item?.visualCenter ?? Qt.point(width / 2, height / 2)
    readonly property real zoom: fit + (1 - fit) * fraction

    active: opened || fraction > 0
    visible: active && !suspended
    focus: opened
    // Keep the original ink and focus colors on the return trip. Disabling
    // the entire subtree would gray every control on the first frame.
    MouseArea {
        anchors.fill: parent
        z: 1
        visible: !window.opened
        acceptedButtons: Qt.AllButtons
        onWheel: event => event.accepted = true
    }
    transform: [
        Scale {
            origin.x: window.center.x
            origin.y: window.center.y
            xScale: window.zoom
            yScale: xScale
        },
        Translate {
            x: (window.sourceBounds.x + window.sourceBounds.width / 2 - window.x - window.center.x) * (1 - window.fraction)
            y: (window.sourceBounds.y + window.sourceBounds.height / 2 - window.y - window.center.y) * (1 - window.fraction)
        }
    ]
    Motion {
        id: motion
        metrics: window.metrics
        opened: window.opened
        suspended: window.suspended || !window.anchored
        enterMs: window.minimized ? K1.restoreMs : K1.openMs
        exitMs: window.minimized ? K1.minimizeMs : K1.closeMs
        enterCurve: K1.openCurve
        exitCurve: K1.closeCurve
    }
}
