import QtQuick

// Mapping is acknowledged by the compositor, independently of visibility.
// Only the request that closed a mapped surface may activate a window.
QtObject {
    id: session
    enum Phase { Closed, Waiting, Cycling, Browsing, Closing }
    property int phase: OverviewSession.Closed
    property bool mapped: false
    property var pending: null
    readonly property bool held: phase === OverviewSession.Waiting || phase === OverviewSession.Cycling
    readonly property bool shown: phase === OverviewSession.Cycling || phase === OverviewSession.Browsing
    readonly property bool active: held || shown
    signal activate(var task, var space)

    function begin(cycling) {
        if (active) return
        pending = null
        phase = cycling ? OverviewSession.Waiting : OverviewSession.Browsing
    }

    readonly property Timer reveal: Timer {
        interval: 70
        running: session.phase === OverviewSession.Waiting
        onTriggered: session.phase = OverviewSession.Cycling
    }

    function dismiss() {
        pending = null
        phase = OverviewSession.Closed
    }

    function accept(task, space) {
        if (!active) return
        pending = {task, space}
        phase = OverviewSession.Closing
        if (!mapped) commit()
    }

    onMappedChanged: if (!mapped) commit()
    function commit() {
        if (phase !== OverviewSession.Closing) return
        const choice = pending
        dismiss()
        activate(choice.task, choice.space)
    }
}
