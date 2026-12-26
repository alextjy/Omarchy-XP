pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons
import qs.Ui
import "TaskModel.js" as TaskModel
import "../k1/qml/Tokens.js" as K1

PanelWindow {
    id: overview
    required property Tasks taskbar
    required property var strings
    required property var background
    signal opening()

    visible: session.shown
    onVisibleChanged: if (visible) {
        Hyprland.refreshToplevels()
        controls.forceActiveFocus()
    }
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "luna-expose"
    // During Super+Tab the compositor already routes the keys. Taking focus
    // too would restore the previous window when the layer disappears.
    WlrLayershell.keyboardFocus: session.phase === OverviewSession.Browsing ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    color: K1.bar
    ShortcutInhibitor { window: overview; enabled: overview.visible && !overview.held }

    property alias mapped: session.mapped
    readonly property alias held: session.held
    readonly property alias activeSession: session.active
    OverviewSession {
        id: session
        onActiveChanged: if (!active) overview.selectedKey = null
        onActivate: (task, space) => overview.commit(task, space)
    }
    property int workspaceId: 0
    property var selectedKey: null
    readonly property var spaces: session.active ? TaskModel.spaces(Hyprland.workspaces.values, taskbar.liveOrder) : []
    readonly property int spaceIndex: Math.max(0, spaces.findIndex(space => space.id === workspaceId))
    readonly property var windows: spaces[spaceIndex]?.tasks ?? []
    // Keep the choice by address, including while other applications open or close.
    readonly property int windowIndex: TaskModel.windowIndex(windows, selectedKey)

    function handle(action, output) {
        if (action !== "next" && action !== "open") {
            if (!held) return
            if (action === "cancel") dismiss()
            else if (action === "release" || action === "accept") accept()
            else navigate(action)
            return
        }
        if (!session.active) {
            opening()
            const monitor = Hyprland.monitors.values.find(item => item.name === output) ?? Hyprland.focusedMonitor
            screen = Quickshell.screens.find(item => item.name === monitor?.name) ?? taskbar.output
            workspaceId = monitor?.activeWorkspace?.id ?? taskbar.activeWorkspace
            session.begin(action === "next")
        }
        if (action === "next") navigate(action)
    }

    function navigate(action) {
        if (action === "next" || action === "previous") stepWindow(action === "next" ? 1 : -1)
        else if (action === "left" || action === "right") chooseSpace(spaceIndex + (action === "left" ? -1 : 1))
        else if (action === "pageUp" || action === "pageDown") programs.turnPage(action === "pageUp" ? -1 : 1)
        else if (action === "home" || action === "end") selectedKey = windows[action === "home" ? 0 : windows.length - 1]?.key ?? null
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
        session.dismiss()
    }

    function accept(task = windows[windowIndex]) {
        session.accept(task, spaces[spaceIndex])
    }

    function commit(task, space) {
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
            GradientStop { position: 0; color: Qt.alpha(K1.deepBlue, 0.8) }
            GradientStop { position: 0.55; color: Qt.alpha(K1.deepBlue, 0.6) }
            GradientStop { position: 1; color: Qt.alpha(K1.deepBlue, 0.78) }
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
                overview.navigate(event.key === Qt.Key_Backtab || (event.modifiers & Qt.ShiftModifier) ? "previous" : "next")
                break
            case Qt.Key_Left:
            case Qt.Key_Right:
                overview.navigate(event.key === Qt.Key_Left ? "left" : "right")
                break
            case Qt.Key_PageUp:
            case Qt.Key_PageDown:
                overview.navigate(event.key === Qt.Key_PageUp ? "pageUp" : "pageDown")
                break
            case Qt.Key_Home:
            case Qt.Key_End:
                overview.navigate(event.key === Qt.Key_Home ? "home" : "end")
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
        Accessible.role: Accessible.List
        Accessible.onPreviousPageAction: turnPage(-1)
        Accessible.onNextPageAction: turnPage(1)

        function turnPage(direction) {
            const next = direction < 0 ? first - 1 : first + capacity
            if (next >= 0 && next < count) step(next - selection)
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            Repeater {
                // Navigation can arrive during the reveal delay. Defer captures until visible.
                model: overview.visible ? Math.max(0, Math.min(strip.capacity, strip.count - strip.first)) : 0
                delegate: strip.delegate
            }
        }

        Repeater {
            model: overview.visible && strip.count > strip.capacity ? 2 : 0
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
                    source: "../k1/controls/task-scroll.png"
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
        Accessible.name: spacesKey.text
        Accessible.onPressAction: if (overview.visible && count) overview.accept(null)
        y: Math.round(overview.height * 0.04)
        readonly property int thumbHeight: Math.round(Math.min(overview.height * 0.165, Style.space(170)))
        preferredWidth: Math.max(Style.space(114),
            Math.round(Math.min(overview.width * 0.36, thumbHeight * overview.width / Math.max(1, overview.height))) + Style.space(28))
        height: thumbHeight + Style.space(K1.touch)
        count: overview.spaces.length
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
            Accessible.focused: selected && !programs.count && overview.visible
            label: overview.strings.t("exposeWorkspace").arg(space?.workspace?.name || String(space?.id ?? ""))
            onClicked: overview.chooseSpace(position)
            onDoubleClicked: overview.accept(null)
        }
    }
    Strip {
        id: programs
        Accessible.name: windowsKey.text
        anchors.top: desktops.bottom
        anchors.bottom: hint.top
        count: overview.windows.length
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
                limitWidth: program.width - 2 * Style.space(K1.inset)
                limitHeight: Math.max(1, program.height - Style.space(52))
                task: overview.visible ? program.task : null
                entry: overview.taskbar.entryFor(window)
                iconId: overview.taskbar.iconId(window)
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
                Accessible.selectable: true
                Accessible.selected: card.selected
                Accessible.focused: card.selected && overview.visible
                Accessible.onPressAction: if (overview.visible && program.task) overview.accept(program.task)
                onClicked: overview.accept(program.task)
            }
        }
    }
    Text {
        visible: !programs.count
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        Accessible.ignored: !visible
        anchors.centerIn: programs
        text: overview.strings.t("exposeEmpty")
        textFormat: Text.PlainText
        color: K1.paper
        font.family: Style.font.family
        font.pixelSize: Style.font.heading
    }
    component Hint: Text {
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        width: Math.min(implicitWidth, (hint.width - legend.columnSpacing) / 2)
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Style.font.caption
        font.family: Style.font.family
        font.pixelSize: Style.font.subtitle
        color: K1.paper
        style: Text.Raised
        styleColor: K1.deepBlue
    }
    Item {
        id: hint
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - Style.space(24)
        height: Math.max(Style.space(64), legend.implicitHeight + 2 * Style.space(K1.gap))
        Grid {
            id: legend
            anchors.centerIn: parent
            columnSpacing: Style.space(K1.group + K1.tight)
            rowSpacing: Style.space(K1.gap)
            columns: windowsKey.implicitWidth + spacesKey.implicitWidth + confirmKey.implicitWidth
                + cancelKey.implicitWidth + 3 * columnSpacing <= hint.width ? 4 : 2
            Hint { id: windowsKey; text: overview.strings.t("exposeWindows"); Accessible.ignored: true }
            Hint { id: spacesKey; text: overview.strings.t("exposeSpaces"); Accessible.ignored: true }
            Hint { id: confirmKey; text: overview.strings.t(overview.held ? "exposeHeld" : "exposeKeys") }
            Hint { id: cancelKey; text: overview.strings.t("exposeCancel") }
        }
    }
}
