pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons

MouseArea {
    id: tile
    required property var space
    required property string label
    required property bool selected
    required property var backdrop
    required property Tasks taskbar
    readonly property var monitor: space?.workspace?.monitor ?? taskbar.monitor
    readonly property var output: Quickshell.screens.find(screen => screen.name === monitor?.name) ?? taskbar.output
    readonly property var windows: space?.tasks.filter(task => !task.minimized) ?? []
    hoverEnabled: true
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.selectable: true
    Accessible.selected: tile.selected
    Accessible.onPressAction: if (visible && enabled && space) clicked(null)

    Rectangle {
        anchors.fill: desktop
        anchors.margins: -Style.space(4)
        radius: Style.space(5)
        color: tile.selected ? "#ffb42c" : tile.containsMouse ? "#77beff" : "#3467b9"
        border.color: tile.selected ? "#fff3a2" : "#b4d6ff"
        border.width: tile.selected ? Style.space(2) : 1
    }
    Rectangle {
        id: desktop
        anchors.horizontalCenter: parent.horizontalCenter
        y: Style.space(7)
        width: parent.width - Style.space(28)
        height: parent.height - Style.space(46)
        clip: true
        color: "#3478c9"
        readonly property real sx: width / Math.max(1, tile.output?.width ?? 1)
        readonly property real sy: height / Math.max(1, tile.output?.height ?? 1)
        Image {
            anchors.fill: parent
            source: tile.backdrop.imageUrl
            asynchronous: true
            sourceSize: tile.backdrop.decodeSize
            fillMode: Image.PreserveAspectCrop
        }
        // Reconstruct the workspace from client geometry. Capturing the
        // monitor here would include the overview and hide inactive desktops.
        Repeater {
            model: tile.windows.length
            delegate: Rectangle {
                required property int index
                readonly property var task: tile.windows[index]
                readonly property var geometry: task?.client?.lastIpcObject
                x: Math.round(((geometry?.at?.[0] ?? 0) - (tile.monitor?.x ?? 0)) * desktop.sx)
                y: Math.round(((geometry?.at?.[1] ?? 0) - (tile.monitor?.y ?? 0)) * desktop.sy)
                width: Math.round((geometry?.size?.[0] ?? 0) * desktop.sx)
                height: Math.round((geometry?.size?.[1] ?? 0) * desktop.sy)
                z: 1 / (1 + Math.max(0, geometry?.focusHistoryID ?? 0))
                color: "#e6effe"
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -1
                    anchors.topMargin: -Math.max(1, Math.round(29 * desktop.sy))
                    color: parent.task?.window?.activated ? "#1564e7" : "#7a96df"
                }
                AppIcon {
                    anchors.centerIn: parent
                    visible: !copy.hasContent
                    width: Math.min(Style.space(22), parent.width, parent.height)
                    appLibrary: tile.taskbar.appLibrary
                    entry: tile.taskbar.entryFor(parent.task?.window)
                    appId: parent.task?.window?.appId || ""
                }
                WindowFeed {
                    id: copy
                    anchors.fill: parent
                    client: parent.task?.client ?? null
                }
            }
        }
        Image {
            visible: !tile.windows.some(task => task.client?.lastIpcObject?.fullscreen === 2)
            z: 2
            anchors.bottom: parent.bottom
            width: parent.width
            height: Math.round(tile.taskbar.height * desktop.sy)
            source: "art/bar.png"
            Image {
                width: Math.round(105 * desktop.sx)
                height: parent.height
                source: "art/start-normal.png"
            }
        }
    }
    Text {
        Accessible.ignored: true
        anchors.top: desktop.bottom
        anchors.topMargin: Style.space(11)
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        maximumLineCount: 1
        text: tile.label
        textFormat: Text.PlainText
        color: tile.selected ? "#ffec95" : "white"
        font.family: Style.font.family
        font.pixelSize: Style.font.title
        font.bold: true
        style: Text.Raised
        styleColor: "#072666"
    }
}
