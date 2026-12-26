pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Rectangle {
    id: preview
    required property DesktopIcons desktop
    property string photo: ""
    readonly property string directory: Quickshell.env("HOME") + "/.local/state/omarchy/current"
    readonly property string backgrounds: directory + "/theme/backgrounds"
    readonly property real ratio: Math.min((width - 4) / Math.max(1, desktop.width),
                                           (height - 4) / Math.max(1, desktop.height + Style.bar.sizeHorizontal))
    readonly property int taskbarHeight: bar.height
    property bool showIcons: true
    color: K1.railText
    border.color: K1.ink
    border.width: 1

    // Omarchy atomically replaces the link, even when the shell service is unavailable.
    FileView {
        path: preview.directory
        watchChanges: true
        preload: false
        printErrors: false
        onFileChanged: refresh.restart()
    }
    Timer {
        id: refresh
        interval: 50
        onTriggered: {
            if (resolve.running) restart()
            else resolve.running = true
        }
    }
    Process {
        id: resolve
        running: true
        command: ["realpath", "-e", "--relative-base=" + preview.backgrounds, "--", preview.directory + "/background"]
        stdout: StdioCollector {
            onStreamFinished: preview.photo = text.replace(/\n$/, "")
        }
    }

    Item {
        id: screen
        anchors.centerIn: parent
        width: parent.width - 4
        height: parent.height - 4
        clip: true
        Image {
            anchors.fill: parent
            source: {
                const name = preview.photo
                if (!name || Util.isVideoPath(name)) return ""
                if (name.startsWith("/")) return Util.fileUrl(name)
                if (/^0[1-7]-.*\.webp$/.test(name)) return "wallpaper/thumbnails/" + name
                return Util.fileUrl(preview.backgrounds + "/" + name)
            }
            sourceSize.width: Math.ceil(screen.width * Screen.devicePixelRatio)
            asynchronous: true
            fillMode: Image.PreserveAspectCrop
        }
        Repeater {
            model: preview.showIcons ? preview.desktop.visibleItems : []
            delegate: Item {
                id: icon
                required property var modelData
                readonly property var point: preview.desktop.layout.positions[modelData.key]
                width: Math.max(4, Math.round(preview.desktop.iconSize * preview.ratio))
                height: width
                x: Math.round(((point?.x ?? 0) + preview.desktop.margin - preview.desktop.scrollX
                              + preview.desktop.cellWidth / 2) * screen.width / Math.max(1, preview.desktop.width) - width / 2)
                y: Math.round(((point?.y ?? 0) + preview.desktop.margin + Style.space(K1.tight))
                              * bar.y / Math.max(1, preview.desktop.height))
                Loader {
                    anchors.fill: parent
                    active: !!icon.modelData.entry
                    sourceComponent: AppIcon {
                        appLibrary: preview.desktop.appLibrary
                        entry: icon.modelData.entry
                    }
                }
                Image {
                    anchors.fill: parent
                    mipmap: true
                    source: preview.desktop.fileModel.thumbnails[icon.modelData.mediaKey]
                            || preview.desktop.artwork(icon.modelData)
                    fillMode: Image.PreserveAspectFit
                }
                Rectangle {
                    y: parent.height + 1
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width * 1.4
                    height: 1
                    color: K1.paper
                }
            }
        }
        Image {
            id: bar
            width: parent.width
            anchors.bottom: parent.bottom
            height: Math.max(5, Math.round(Style.bar.sizeHorizontal * preview.ratio))
            source: "../k1/controls/bar.png"
            Image {
                height: parent.height
                width: height * 3
                source: "../k1/controls/start-normal.png"
                Text {
                    Accessible.ignored: true
                    anchors.centerIn: parent
                    font.pixelSize: Math.max(4, parent.height * 0.6)
                    font.bold: true
                    color: K1.paper
                    text: preview.desktop.preferences.strings.t("start")
                }
            }
            Image {
                anchors.right: parent.right
                height: parent.height
                width: height * 4
                source: "../k1/controls/tray.png"
            }
        }
    }
}
