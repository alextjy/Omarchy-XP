import QtQuick

// One clock drives all geometry of a surface. Reverse at the current
// fraction and stop synchronously when motion is disabled.
NumberAnimation {
    id: motion
    property QtObject metrics: Theme
    required property bool opened
    property bool suspended: false
    required property int enterMs
    required property int exitMs
    required property var enterCurve
    required property var exitCurve
    property real progress: 0
    readonly property bool immediate: suspended || motion.metrics.reduceMotion

    target: motion
    property: "progress"
    easing.type: Easing.BezierSpline
    easing.bezierCurve: (opened ? enterCurve : exitCurve).concat([1, 1])

    Component.onCompleted: if (opened && !running) progress = 1
    onOpenedChanged: {
        stop()
        const end = opened ? 1 : 0
        const remaining = Math.abs(end - progress)
        if (immediate || !remaining) {
            progress = end
            return
        }
        from = progress
        to = end
        duration = Math.max(1, Math.round(remaining * (opened ? enterMs : exitMs)))
        start()
    }
    onImmediateChanged: if (immediate) {
        stop()
        progress = opened ? 1 : 0
    }
}
