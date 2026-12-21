pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Qt.labs.folderlistmodel
import Quickshell
import qs.Commons
import "ShelfOptions.js" as Shelf

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var options: host.shelf
    readonly property var order: options.items.concat(Shelf.kinds.filter(key => !options.items.includes(key)))
    readonly property string home: Quickshell.env("HOME")
    spacing: Style.space(12)

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: "#384964"
    }

    SettingsSection {
        title: panel.strings.t("shelfTab")
        art: "pointer"
        contentItem: Column {
            spacing: Style.space(5)
            LunaCheck {
                width: parent.width
                text: panel.strings.t("shelf.enabled")
                checked: panel.options.enabled
                onPicked: next => panel.host.setShelf({enabled: next})
            }
            PreferenceChoice {
                caption: panel.strings.t("shelf.edge")
                selection: panel.options.edge
                choices: Object.keys(Shelf.edges).map(key => ({value: key, label: panel.strings.t(Shelf.edges[key])}))
                onPicked: value => panel.host.setShelf({edge: value})
            }
            PreferenceChoice {
                caption: panel.strings.t("hotCornerDelay")
                selection: String(panel.options.delay)
                choices: Shelf.delays.map(ms => ({value: String(ms),
                    label: panel.strings.t("unit.milliseconds").arg(I18n.formatNumber(ms))}))
                onPicked: value => panel.host.setShelf({delay: Number(value)})
            }
            Label { text: panel.strings.t("shelf.hint") }
        }
    }

    SettingsSection {
        title: panel.strings.t("shelf.items")
        art: "clipboard"
        contentItem: Column {
            spacing: Style.space(3)
            Repeater {
                id: orderRows
                model: Shelf.kinds.length
                delegate: Item {
                    id: row
                    required property int index
                    readonly property string key: panel.order[index]
                    width: parent.width
                    height: Style.space(26)
                    function move(offset) {
                        const next = panel.options.items.slice()
                        const [moving] = next.splice(index, 1)
                        next.splice(index + offset, 0, moving)
                        if (panel.host.setShelf({items: next}))
                            orderRows.itemAt(index + offset).focusCheck()
                    }
                    function focusCheck() { check.forceActiveFocus(Qt.TabFocusReason) }
                    LunaCheck {
                        id: check
                        width: Math.max(0, controls.x - Style.space(5))
                        text: panel.strings.t("shelf." + row.key)
                        checked: panel.options.items.includes(row.key)
                        enabled: !checked || panel.options.items.length > 1
                        onPicked: next => panel.host.setShelf({items: next ? panel.options.items.concat(row.key)
                            : panel.options.items.filter(key => key !== row.key)})
                    }
                    Row {
                        id: controls
                        anchors.right: parent.right
                        visible: check.checked
                        spacing: Style.space(5)
                        LunaButton {
                            width: Math.min(implicitWidth, row.width * 0.24)
                            enabled: row.index > 0
                            text: panel.strings.t("resource.moveUp")
                            Accessible.name: text + " " + check.text
                            onClicked: row.move(-1)
                        }
                        LunaButton {
                            width: Math.min(implicitWidth, row.width * 0.24)
                            enabled: row.index < panel.options.items.length - 1
                            text: panel.strings.t("resource.moveDown")
                            Accessible.name: text + " " + check.text
                            onClicked: row.move(1)
                        }
                    }
                }
            }
        }
    }

    SettingsSection {
        title: panel.strings.t("shelf.storage")
        art: "folder"
        contentItem: Column {
            spacing: Style.space(7)
            Label { text: panel.strings.t("shelf.storageHint") }
            ShelfField {
                id: location
                width: parent.width
                text: panel.options.root
                enabled: !prepare.busy
                Accessible.name: panel.strings.t("shelf.storage")
                onTextChanged: prepare.failed = false
                onAccepted: if (apply.enabled) apply.click()
                Keys.onEscapePressed: event => {
                    event.accepted = browser.active || text !== panel.options.root
                    if (browser.active) browser.cancel()
                    else text = panel.options.root
                }
                DropArea {
                    anchors.fill: parent
                    onDropped: drop => {
                        const paths = Shelf.localPaths(drop.urls)
                        if (paths.length === 1 && (drop.supportedActions & Qt.CopyAction)) {
                            location.text = paths[0]
                            drop.accept(Qt.CopyAction)
                        } else drop.accepted = false
                    }
                }
            }
            Row {
                spacing: Style.space(6)
                LunaButton {
                    text: panel.strings.t("shelf.browse")
                    enabled: !prepare.busy
                    onClicked: {
                        if (browser.active) browser.cancel()
                        else {
                            browser.previous = location.text
                            browser.active = true
                            browser.item.forceActiveFocus()
                        }
                    }
                }
                LunaButton {
                    id: apply
                    text: panel.strings.t("omarchy.apply")
                    enabled: !!location.text.trim() && location.text.trim() !== panel.options.root && !prepare.busy
                    onClicked: prepare.run({action: "prepare", root: location.text.trim()})
                }
            }
            ShelfRequest {
                id: prepare
                property bool failed: false
                onFinished: (query, reply) => {
                    failed = !reply
                    if (reply && panel.host.setShelf({root: query.root})) browser.active = false
                }
            }
            Label { visible: prepare.failed; color: "#a22413"; text: panel.strings.t("shelf.error") }
            Loader {
                id: browser
                active: false
                enabled: !prepare.busy
                property string previous
                function cancel() {
                    active = false
                    location.text = previous
                    location.forceActiveFocus()
                }
                width: parent.width
                sourceComponent: ListView {
                    id: folders
                    implicitHeight: Style.space(140)
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: FolderListModel {
                        id: directory
                        folder: Util.fileUrl(panel.home)
                        showFiles: false
                        showDotAndDotDot: true
                        showOnlyReadable: true
                    }
                    Keys.onEscapePressed: browser.cancel()
                    Keys.onReturnPressed: currentItem?.click()
                    ScrollBar.vertical: LunaScrollBar { id: scroll }
                    delegate: LunaButton {
                        required property string fileName
                        required property url fileUrl
                        width: folders.width - (scroll.visible ? scroll.width : 0)
                        text: fileName === "." ? panel.strings.t("shelf.choose") : fileName
                        primary: ListView.isCurrentItem
                        onClicked: {
                            if (fileName === ".") browser.active = false
                            else {
                                directory.folder = fileUrl
                                location.text = decodeURIComponent(directory.folder.toString().slice(7))
                                folders.currentIndex = 0
                            }
                        }
                    }
                    Component.onCompleted: location.text = panel.home
                }
            }
        }
    }
}
