pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Io
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "PythonHelper.js" as Helper

Item {
    id: page
    required property var strings
    signal openPackages()
    property string warning: ""
    property bool available: false
    property bool enlarged: false
    property size canvas: Qt.size(1280, 820)
    readonly property string language: strings.language
    readonly property string problem: editor.status === Loader.Error ? "displayFailed" : editor.item?.problem || warning
    readonly property bool ready: editor.item?.ready ?? false
    readonly property bool canEnlarge: ready && fit < scaleFactor - 0.01
    readonly property bool zoomed: enlarged && canEnlarge
    readonly property bool hasDialog: editor.item?.hasDialog ?? false
    readonly property bool sendShortcuts: editor.item?.sendShortcuts ?? false
    readonly property real scaleFactor: Style.space(100) / 100
    readonly property real fit: Math.max(0, Math.min(width / canvas.width, height / canvas.height))
    readonly property bool packages: ["missing", "missingDesktop", "missingDisplay"].includes(problem)
    readonly property bool stopped: ["stopped", "startFailed"].includes(problem)

    Component.onCompleted: refresh()
    onLanguageChanged: if (available) refresh()

    function closeDialog() {
        editor.item?.closeDialog()
    }

    function setSendShortcuts(enabled) {
        editor.item.sendShortcuts = enabled
        if (enabled) editor.item.forceActiveFocus(Qt.ShortcutFocusReason)
    }

    function refresh(start = false) {
        if (probe.running) return
        retry.stop()
        available = false
        warning = ""
        probe.command = probe.helper.concat(JSON.stringify({desktop: true, start}))
        probe.running = true
    }

    Timer {
        id: retry
        interval: 1200
        onTriggered: page.refresh()
    }
    Process {
        id: probe
        readonly property var helper: Helper.command(Qt.resolvedUrl("openlogi.py"))
        stdout: StdioCollector { waitForEnd: true }
        onExited: code => {
            let result
            try {
                if (code === 0) result = JSON.parse(stdout.text)
            } catch (error) {}
            if (result?.ready) {
                // Keep room for the device, hotspot labels and the inspector.
                // Freeze this size while editing so a resize preserves the open page.
                const factor = Math.max(1 / page.scaleFactor, 1120 / Math.max(1, page.width),
                                        710 / Math.max(1, page.height))
                page.canvas = Qt.size(Math.max(1120, Math.min(1536, Math.round(page.width * factor))),
                                      Math.max(710, Math.min(960, Math.round(page.height * factor))))
                page.available = true
                return
            }
            page.warning = result?.warning || "failed"
            if (page.warning === "scanning") retry.restart()
        }
    }

    Rectangle {
        visible: page.ready
        anchors.fill: parent
        color: K1.tools
        border.color: K1.field
    }
    Flickable {
        id: view
        anchors.fill: parent
        anchors.rightMargin: page.zoomed ? vertical.width : 0
        anchors.bottomMargin: page.zoomed ? horizontal.width : 0
        clip: true
        // The embedded device canvas handles its own wheel and drag gestures.
        interactive: false
        contentWidth: Math.max(width, editor.width)
        contentHeight: Math.max(height, editor.height)
        ScrollBar.vertical: LunaScrollBar {
            id: vertical
            parent: page
            anchors.right: parent.right
            height: view.height
        }

        Loader {
            id: editor
            readonly property real zoom: page.zoomed ? page.scaleFactor : page.fit
            width: Math.round(page.canvas.width * zoom)
            height: Math.round(page.canvas.height * zoom)
            x: Math.max(0, Math.floor((view.width - width) / 2))
            y: Math.max(0, Math.floor((view.height - height) / 2))
            active: page.available
            // Resolve the directory first. Quickshell rewrites a QML URL to
            // qs:@/qs/…, where Qt cannot find the adjacent native plugin.
            source: Qt.resolvedUrl("capture/").toString().replace(/^qs:/, "file:") + "Logitech.qml"
            onLoaded: item.start(page.language, page.canvas)
        }
    }
    LunaScrollBar {
        id: horizontal
        height: view.width
        y: page.height
        rotation: -90
        transformOrigin: Item.TopLeft
        size: view.visibleArea.widthRatio
        position: view.visibleArea.xPosition
        onPositionChanged: if (page.zoomed) view.contentX = position * view.contentWidth
    }

    Column {
        anchors.centerIn: parent
        visible: !page.ready
        width: Math.min(parent.width - Style.space(16), Style.space(440))
        spacing: Style.space(K1.inset)
        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            source: "art/mouse.png"
            width: Style.space(32)
            height: width
        }
        Text {
            width: parent.width
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            text: page.strings.t("logi." + (page.problem || "loading"))
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            color: K1.railText
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
        Flow {
            visible: !!page.problem && page.problem !== "scanning"
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Style.space(K1.gap)
            width: Math.min(parent.width, retryButton.width + (service.visible ? service.width + spacing : 0))
            LunaButton {
                id: service
                visible: page.stopped || page.packages
                text: page.strings.t(page.packages ? "openUpdates" : "logi.start")
                onClicked: page.packages ? page.openPackages() : page.refresh(true)
            }
            LunaButton {
                id: retryButton
                text: page.strings.t("logi.refresh")
                onClicked: page.refresh()
            }
        }
    }
}
