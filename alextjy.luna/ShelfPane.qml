pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ShelfOptions.js" as Shelf
import "../k1/qml/Tokens.js" as K1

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
    readonly property bool dense: width < Style.space(280)
    readonly property int textSize: dense ? Style.space(K1.caption) : Style.font.body
    readonly property int inset: Style.space(dense ? K1.gap : K1.group)
    readonly property int rowHeight: Style.space(dense || view.shallow ? K1.navHeight : K1.menuRow)
    readonly property color rule: K1.warmRule
    Accessible.role: Accessible.Grouping
    Accessible.name: heading.text
    signal retry()
    signal received(var query, var reply)
    color: "transparent"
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

    Item {
        id: header
        width: parent.width
        height: Style.space(pane.view.shallow ? K1.buttonHeight : 38)
        readonly property int inset: Style.space(pane.dense ? K1.gap : K1.inset)
        Image {
            id: icon
            anchors.verticalCenter: parent.verticalCenter
            x: header.inset
            visible: actions.x >= Style.space(135)
            width: visible ? Style.space(22) : 0
            height: width
            source: pane.kind === "tasks" ? "art/tasks.png" : "art/" + Shelf.icons[pane.kind] + ".png"
            mipmap: true
        }
        Text {
            id: heading
            Accessible.ignored: true
            anchors { left: icon.right; leftMargin: icon.visible ? Style.space(K1.gap) : 0; right: count.left; verticalCenter: parent.verticalCenter }
            color: K1.railText
            font.family: Style.font.family
            font.pixelSize: pane.textSize
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: pane.strings.t("shelf." + pane.kind)
            HoverHandler { id: titleHover }
            LunaTip { text: heading.text; visible: titleHover.hovered && heading.truncated }
        }
        Text {
            id: count
            anchors { right: actions.left; rightMargin: Style.space(K1.tight); verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, Math.max(0, actions.x - icon.x - icon.width - Style.space(75)))
            text: pane.detail
            textFormat: Text.PlainText
            color: K1.muted
            font.family: K1.mono
            font.pixelSize: Style.space(K1.caption)
            elide: Text.ElideRight
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            HoverHandler { id: countHover }
            LunaTip { text: count.text; visible: countHover.hovered && count.truncated }
        }
        Row {
            id: actions
            anchors { right: parent.right; rightMargin: header.inset; verticalCenter: parent.verticalCenter }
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
        anchors {
            top: header.bottom; bottom: status.top; left: parent.left; right: parent.right
            margins: pane.inset
            topMargin: Style.space(pane.view.shallow ? K1.tight : K1.gap)
            bottomMargin: Style.space(pane.view.shallow ? K1.tight : K1.gap)
        }
        clip: true
    }
    Rectangle {
        id: status
        visible: pane.failed || !!pane.message
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        height: visible ? Math.max(Style.space(K1.buttonHeight), info.implicitHeight + Style.space(K1.gap)) : 0
        color: K1.warmSelect
        Text {
            id: info
            Accessible.role: pane.failed || pane.message === "shelf.dropError" || pane.message === "shelf.conflict"
                ? Accessible.AlertMessage : Accessible.StaticText
            Accessible.name: text
            anchors { left: parent.left; right: retry.left; margins: Style.space(K1.tight); verticalCenter: parent.verticalCenter }
            color: pane.failed ? K1.danger : K1.railText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: status.visible ? pane.strings.t(pane.failed ? "shelf.error" : pane.message) : ""
            font.family: Style.font.family
            font.pixelSize: pane.textSize
        }
        ShelfButton {
            id: retry
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: pane.strings.t(pane.failed ? "shelf.retry" : "close")
            glyph: pane.failed ? "" : "×"
            image: pane.failed ? "art/update.png" : ""
            onClicked: {
                if (pane.failed) pane.retry()
                else pane.message = ""
            }
        }
    }
}
