pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons
import qs.Ui
import "TaskModel.js" as TaskModel

PanelWindow {
    id: overview
    required property Tasks taskbar
    required property var strings
    required property var background
    signal opening()

    visible: false
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "luna-expose"
    // During Super+Tab the compositor already routes the keys. Taking focus
    // too would restore the previous window when the layer disappears.
    WlrLayershell.keyboardFocus: held ? WlrKeyboardFocus.None : WlrKeyboardFocus.Exclusive
    color: "#3357ad"
    ShortcutInhibitor { window: overview; enabled: overview.visible && !overview.held }

    property bool held: false
    property bool mapped: false
    property var pending: null
    onMappedChanged: if (!mapped) commit()
    property int workspaceId: 0
    property var selectedKey: null
    readonly property var spaces: visible || held ? TaskModel.spaces(Hyprland.workspaces.values, taskbar.liveOrder) : []
    readonly property int spaceIndex: Math.max(0, spaces.findIndex(space => space.id === workspaceId))
    readonly property var windows: spaces[spaceIndex]?.tasks ?? []
    // Keep the choice by address, including while other applications open or close.
    readonly property int windowIndex: TaskModel.windowIndex(windows, selectedKey)

    function handle(action, output) {
        if (action !== "next" && action !== "open") {
            if (!held) return
            if (action === "left" || action === "right") chooseSpace(spaceIndex + (action === "left" ? -1 : 1))
            else if (action === "previous") stepWindow(-1)
            else if (action === "cancel") dismiss()
            else if (action === "release" || action === "accept") accept()
            return
        }
        if (!visible && !held) {
            pending = null
            opening()
            const monitor = Hyprland.monitors.values.find(item => item.name === output) ?? Hyprland.focusedMonitor
            screen = Quickshell.screens.find(item => item.name === monitor?.name) ?? taskbar.output
            workspaceId = monitor?.activeWorkspace?.id ?? taskbar.activeWorkspace
            held = action === "next"
            if (held) reveal.start()
            else showOverview()
        }
        if (action === "next") stepWindow(1)
    }

    // A quick tap switches directly without mapping a full-screen surface.
    Timer { id: reveal; interval: 70; onTriggered: overview.showOverview() }
    function showOverview() {
        Hyprland.refreshToplevels()
        visible = true
        controls.forceActiveFocus()
    }

    function stepWindow(delta) {
        if (windows.length)
            selectedKey = windows[(windowIndex + delta + windows.length) % windows.length].key
    }

    function chooseSpace(index) {
        if (!spaces.length) return
        workspaceId = spaces[(index + spaces.length) % spaces.length].id
        selectedKey = null
    }

    function dismiss() {
        reveal.stop()
        visible = false
        held = false
        selectedKey = null
        pending = null
    }

    function accept(task = windows[windowIndex]) {
        const choice = {task, space: spaces[spaceIndex]}
        dismiss()
        // Closing a mapped layer can restore both keyboard and monitor focus.
        // A tap that ended before the first frame has no close event to wait for.
        pending = choice
        if (!mapped) commit()
    }

    function commit() {
        if (!pending) return
        const {task, space} = pending
        pending = null
        // When crossing outputs, move the active monitor with the window.
        // Taskbar activation alone deliberately keeps the pointer in place.
        if (space?.workspace && (!task?.window || space.workspace.monitor !== Hyprland.focusedMonitor))
            space.workspace.activate()
        if (task?.window) taskbar.switchTo(task)
        else if (!space?.workspace && space?.id > 0)
            taskbar.dispatchAtPointer(['hl.dsp.focus({ workspace = "' + space.id + '" })'])
    }

    // Use the shell's existing decode for the desktop and all miniatures.
    BackgroundMedia {
        id: wallpaper
        anchors.fill: parent
        path: overview.visible ? overview.background?.displayedBackground
            || Quickshell.env("HOME") + "/.local/state/omarchy/current/background" : ""
        version: overview.background?.reloadVersion ?? 0
        cached: true
        constrainDecode: true
        decodeSize: overview.background?.panelForScreen(overview.screen)?.decodeSize(path)
            ?? Qt.size(overview.width, overview.height)
    }
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#cc042578" }
            GradientStop { position: 0.55; color: "#99001c55" }
            GradientStop { position: 1; color: "#c8001856" }
        }
    }
    MouseArea {
        id: controls
        anchors.fill: parent
        focus: true
        acceptedButtons: Qt.AllButtons
        onClicked: overview.dismiss()
        Keys.onPressed: event => {
            switch (event.key) {
            case Qt.Key_Tab:
            case Qt.Key_Backtab:
                overview.stepWindow(event.key === Qt.Key_Backtab || (event.modifiers & Qt.ShiftModifier) ? -1 : 1)
                break
            case Qt.Key_Left:
            case Qt.Key_Right:
                overview.chooseSpace(overview.spaceIndex + (event.key === Qt.Key_Left ? -1 : 1))
                break
            case Qt.Key_PageUp:
            case Qt.Key_PageDown:
                programs.turnPage(event.key === Qt.Key_PageUp ? -1 : 1)
                break
            case Qt.Key_Home:
            case Qt.Key_End:
                overview.selectedKey = overview.windows[event.key === Qt.Key_Home ? 0 : overview.windows.length - 1]?.key ?? null
                break
            case Qt.Key_F4:
                if (!(event.modifiers & Qt.AltModifier)) return
                overview.dismiss()
                break
            case Qt.Key_Escape:
                overview.dismiss()
                break
            case Qt.Key_Return:
            case Qt.Key_Enter:
                overview.accept()
                break
            default: return
            }
            event.accepted = true
        }
    }

    // Derive the visible slots from the choice itself. ListView can reset
    // its currentIndex to zero when the first window list arrives.
    component Strip: Item {
        id: strip
        required property int count
        required property int selection
        required property int preferredWidth
        required property Component delegate
        readonly property int available: Math.max(1, width - Style.space(72))
        readonly property int capacity: Math.max(1, Math.floor(available / Math.max(1, preferredWidth)))
        readonly property int first: Math.floor(Math.max(0, selection) / capacity) * capacity
        readonly property int cellWidth: Math.min(preferredWidth, available)
        signal step(int delta)
        width: parent.width

        function turnPage(direction) {
            const next = direction < 0 ? first - 1 : first + capacity
            if (next >= 0 && next < count) step(next - selection)
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            Repeater {
                model: Math.max(0, Math.min(strip.capacity, strip.count - strip.first))
                delegate: strip.delegate
            }
        }

        Repeater {
            model: strip.count > strip.capacity ? 2 : 0
            delegate: MouseArea {
                id: arrow
                required property int index
                width: Style.space(36)
                height: Math.min(strip.height, Style.space(68))
                x: index === 0 ? 0 : strip.width - width
                anchors.verticalCenter: parent.verticalCenter
                enabled: index === 0 ? strip.first > 0 : strip.first + strip.capacity < strip.count
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: overview.strings.t(index === 0 ? "previous" : "next")
                Accessible.onPressAction: if (enabled) clicked(null)
                onClicked: strip.turnPage(index === 0 ? -1 : 1)
                Image {
                    anchors.centerIn: parent
                    width: Style.space(22)
                    height: width
                    rotation: -90
                    source: "art/task-scroll.png"
                    sourceClipRect: Qt.rect(0, (4 * arrow.index + (!arrow.enabled ? 3 : arrow.containsPress ? 2 : arrow.containsMouse ? 1 : 0)) * 17, 17, 17)
                    opacity: arrow.enabled ? 1 : 0.45
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.NoButton
            property real scroll: 0
            Timer { id: resetScroll; interval: 200; onTriggered: parent.scroll = 0 }
            onWheel: event => {
                const delta = event.angleDelta.y || event.angleDelta.x || event.pixelDelta.y || event.pixelDelta.x
                if (scroll * delta < 0) scroll = 0
                scroll += delta
                if (Math.abs(scroll) >= 60) {
                    strip.step(scroll > 0 ? -1 : 1)
                    scroll = 0
                }
                resetScroll.restart()
                event.accepted = true
            }
        }
        DragHandler {
            target: null
            enabled: strip.count > strip.capacity
            yAxis.enabled: false
            onActiveChanged: {
                if (active) return
                const distance = centroid.position.x - centroid.pressPosition.x
                if (Math.abs(distance) > Style.space(30)) strip.turnPage(distance > 0 ? -1 : 1)
            }
        }
    }

    Strip {
        id: desktops
        y: Math.round(overview.height * 0.04)
        readonly property int thumbHeight: Math.round(Math.min(overview.height * 0.165, Style.space(170)))
        preferredWidth: Math.max(Style.space(114),
            Math.round(Math.min(overview.width * 0.36, thumbHeight * overview.width / Math.max(1, overview.height))) + Style.space(28))
        height: thumbHeight + Style.space(46)
        count: overview.visible ? overview.spaces.length : 0
        selection: overview.spaceIndex
        onStep: delta => overview.chooseSpace(selection + delta)
        delegate: WorkspacePreview {
            required property int index
            readonly property int position: desktops.first + index
            width: desktops.cellWidth
            height: desktops.height
            space: overview.spaces[position]
            taskbar: overview.taskbar
            backdrop: wallpaper
            selected: overview.spaceIndex === position
            label: overview.strings.t("exposeWorkspace").arg(space?.workspace?.name || String(space?.id ?? ""))
            onClicked: overview.chooseSpace(position)
            onDoubleClicked: overview.accept(null)
        }
    }
    Strip {
        id: programs
        anchors.top: desktops.bottom
        anchors.bottom: hint.top
        count: overview.visible ? overview.windows.length : 0
        selection: overview.windowIndex
        readonly property int columns: Math.max(1, Math.min(count, Math.floor(available / Style.space(212))))
        preferredWidth: Math.floor(Math.min(available / columns, overview.width * (count === 1 ? 0.62 : 0.8)))
        onStep: delta => overview.stepWindow(delta)
        delegate: Item {
            id: program
            required property int index
            readonly property int position: programs.first + index
            readonly property var task: overview.windows[position]
            width: programs.cellWidth
            height: programs.height
            WindowPreview {
                id: card
                anchors.centerIn: parent
                limitWidth: program.width - Style.space(26)
                limitHeight: Math.max(1, program.height - Style.space(52))
                task: overview.visible ? program.task : null
                entry: overview.taskbar.entryFor(window)
                appLibrary: overview.taskbar.appLibrary
                selected: overview.windowIndex === program.position
                captionActive: selected
                hot: mouse.containsMouse
            }
            MouseArea {
                id: mouse
                anchors.fill: card
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: card.title
                Accessible.onPressAction: overview.accept(program.task)
                onClicked: overview.accept(program.task)
            }
        }
    }
    Text {
        visible: !programs.count
        anchors.centerIn: programs
        text: overview.strings.t("exposeEmpty")
        textFormat: Text.PlainText
        color: "white"
        font.family: Style.font.family
        font.pixelSize: Style.font.heading
    }
    component Hint: Text {
        width: Math.min(implicitWidth, (hint.width - legend.columnSpacing) / 2)
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Style.font.caption
        font.family: Style.font.family
        font.pixelSize: Style.font.subtitle
        color: "white"
        style: Text.Raised
        styleColor: "#001354"
    }
    Item {
        id: hint
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - Style.space(24)
        height: Math.max(Style.space(64), legend.implicitHeight + Style.space(18))
        Grid {
            id: legend
            anchors.centerIn: parent
            columnSpacing: Style.space(20)
            rowSpacing: Style.space(6)
            columns: windowsKey.implicitWidth + spacesKey.implicitWidth + confirmKey.implicitWidth
                + cancelKey.implicitWidth + 3 * columnSpacing <= hint.width ? 4 : 2
            Hint { id: windowsKey; text: overview.strings.t("exposeWindows") }
            Hint { id: spacesKey; text: overview.strings.t("exposeSpaces") }
            Hint { id: confirmKey; text: overview.strings.t(overview.held ? "exposeHeld" : "exposeKeys") }
            Hint { id: cancelKey; text: overview.strings.t("exposeCancel") }
        }
    }
}
