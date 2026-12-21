pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ShelfOptions.js" as Shelf

Rectangle {
    id: pane
    required property var view
    required property string kind
    readonly property var host: view.host
    readonly property var strings: view.strings
    readonly property string rootPath: view.session.root
    property alias tools: buttons.data
    property alias area: body
    property alias io: request
    property string folder: ""
    property string message: ""
    property bool failed: false
    property bool editing: false
    property bool pending: request.busy
    property string detail: ""
    Accessible.role: Accessible.Grouping
    Accessible.name: heading.text
    signal retry()
    signal received(var query, var reply)
    border.color: "#6786b7"
    color: "white"
    clip: true

    function run(query) {
        if (request.busy) return
        failed = false
        message = ""
        request.run(Object.assign({root: rootPath, kind}, query))
    }

    ShelfRequest {
        id: request
        onFinished: (query, reply) => {
            if (reply?.folder) pane.folder = reply.folder
            pane.failed = !reply
            pane.received(query, reply)
        }
    }

    Rectangle {
        id: header
        x: 1
        y: 1
        width: parent.width - 2
        height: Style.space(34)
        gradient: Gradient {
            GradientStop { position: 0; color: "#ffffff" }
            GradientStop { position: 0.96; color: "#d6e5fc" }
            GradientStop { position: 1; color: "#9db4d8" }
        }
        Image {
            id: icon
            anchors.verticalCenter: parent.verticalCenter
            x: Style.space(7)
            width: Style.space(20)
            height: width
            source: "art/" + Shelf.icons[pane.kind] + ".png"
            mipmap: true
        }
        Text {
            id: heading
            Accessible.ignored: true
            anchors { left: icon.right; leftMargin: Style.space(6); right: actions.left; verticalCenter: parent.verticalCenter }
            color: "#12468d"
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            font.bold: true
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: pane.strings.t("shelf." + pane.kind) + pane.detail
        }
        Row {
            id: actions
            anchors { right: parent.right; rightMargin: Style.space(3); verticalCenter: parent.verticalCenter }
            Row { id: buttons }
            ShelfButton {
                image: "files/art/folder-sm.png"
                text: pane.strings.t("shelf.openFolder")
                Accessible.description: pane.folder
                enabled: !!pane.folder
                onClicked: pane.host.locations.open(pane.folder)
            }
        }
    }

    Item {
        id: body
        anchors { top: header.bottom; bottom: status.top; left: parent.left; right: parent.right; margins: 1 }
        clip: true
    }
    Rectangle {
        id: status
        visible: pane.failed || !!pane.message
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        height: visible ? Math.max(Style.space(30), info.implicitHeight + Style.space(6)) : 0
        color: "#fff7ce"
        Text {
            id: info
            Accessible.role: pane.failed || pane.message === "shelf.dropError" || pane.message === "shelf.conflict"
                ? Accessible.AlertMessage : Accessible.StaticText
            Accessible.name: text
            anchors { left: parent.left; right: retry.left; margins: Style.space(5); verticalCenter: parent.verticalCenter }
            color: pane.failed ? "#9d2108" : "#123976"
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: status.visible ? pane.strings.t(pane.failed ? "shelf.error" : pane.message) : ""
            font.family: Style.font.family
            font.pixelSize: Style.font.body
        }
        ShelfButton {
            id: retry
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: pane.strings.t(pane.failed ? "shelf.retry" : "close")
            glyph: pane.failed ? "↻" : ""
            image: pane.failed ? "" : "art/remove.png"
            onClicked: {
                if (pane.failed) pane.retry()
                else pane.message = ""
            }
        }
    }
}
