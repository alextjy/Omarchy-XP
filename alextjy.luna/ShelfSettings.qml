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
    readonly property string home: Quickshell.env("HOME")
    spacing: Style.space(12)

    component Label: Text {
        Accessible.role: Accessible.StaticText
        Accessible.name: text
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
        contentItem: OrderedChecks {
            strings: panel.strings
            kinds: Shelf.kinds
            items: panel.options.items
            label: key => panel.strings.t("shelf." + key)
            save: items => panel.host.setShelf({items})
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
                    Accessible.expandable: true
                    Accessible.expanded: browser.active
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
            Label {
                visible: prepare.failed
                Accessible.role: Accessible.AlertMessage
                color: "#a22413"
                text: panel.strings.t("shelf.error")
            }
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
                    Accessible.role: Accessible.List
                    Accessible.name: panel.strings.t("shelf.storage")
                    Accessible.description: location.text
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
                    ScrollBar.vertical: LunaScrollBar {
                        id: scroll
                        Accessible.name: panel.strings.t("shelf.storage")
                    }
                    delegate: LunaButton {
                        required property string fileName
                        required property url fileUrl
                        width: folders.width - (scroll.visible ? scroll.width : 0)
                        text: fileName === "." ? panel.strings.t("shelf.choose") : fileName
                        primary: ListView.isCurrentItem
                        Accessible.role: Accessible.ListItem
                        Accessible.selectable: true
                        Accessible.selected: primary
                        Accessible.onPressAction: if (visible && enabled) click()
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
