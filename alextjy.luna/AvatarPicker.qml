pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Qt.labs.folderlistmodel
import Quickshell
import Quickshell.Io
import qs.Commons
import "../k1/qml/Tokens.js" as K1

LunaDialog {
    id: picker
    required property DesktopLocations locations
    text: strings.t("profile")
    readonly property var names: preview.names
    property string choice: preview.saved
    readonly property bool modified: choice !== preview.saved
    property bool browsing: false
    property string savePhase: "idle"
    readonly property bool saving: savePhase === "converting" || savePhase === "writing"
    onChoiceChanged: if (savePhase === "failed") savePhase = "idle"
    focus: true
    enabled: !saving
    Component.onCompleted: gallery.forceActiveFocus()
    Keys.onEscapePressed: cancel()
    Keys.onReturnPressed: apply()
    Keys.onEnterPressed: apply()
    onBrowsingChanged: if (!browsing) gallery.forceActiveFocus()

    function cancel() {
        if (browsing) browsing = false
        else dismiss()
    }

    function save(picture) {
        // FileView skips the write and its saved signal for identical bytes.
        if (picture === preview.saved) dismiss()
        else {
            savePhase = "writing"
            account.setText(picture + "\n")
        }
    }

    function apply() {
        if (saving || !modified || preview.status !== Image.Ready) return
        if (choice.startsWith("file:///")) {
            savePhase = "converting"
            convert.running = true
        } else save(choice)
    }

    function moveChoice(index) {
        const next = Math.max(0, Math.min(names.length - 1, index))
        choice = names[next]
        gallery.positionViewAtIndex(next, GridView.Contain)
    }

    FileView {
        id: account
        path: I18n.configHome + "/omarchy/luna-avatar"
        atomicWrites: true
        printErrors: false
        onSaved: picker.dismiss()
        onSaveFailed: {
            reload()
            picker.savePhase = "failed"
        }
    }

    // Store a small self-contained picture so lock and Start always use
    // the same crop, even after the original file moves or is unmounted.
    CommandProcess {
        id: convert
        command: ["python3", decodeURIComponent(Qt.resolvedUrl("avatar-image").toString().slice(7)), picker.choice]
        stdout: StdioCollector { waitForEnd: true }
        onCompleted: (code, crashed) => {
            if (!code && !crashed && stdout.text.startsWith("data:image/png;base64,")) picker.save(stdout.text.trim())
            else picker.savePhase = "failed"
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: picker.caption.bottom
        anchors.bottom: buttons.top
        anchors.margins: Style.space(K1.inset)
        color: K1.paper
        border.color: K1.field
        clip: true

        Rectangle {
            id: sample
            width: Style.space(56)
            height: width
            x: Style.space(K1.inset)
            y: Style.space(K1.inset)
            radius: 4
            border.color: K1.accent
            border.width: 2
            Avatar {
                id: preview
                anchors.fill: parent
                anchors.margins: 3
                picture: picker.choice
                sourceSize: Qt.size(160, 160)
            }
        }
        Text {
            Accessible.role: error ? Accessible.AlertMessage : Accessible.StaticText
            Accessible.name: text
            anchors.left: sample.right
            anchors.leftMargin: Style.space(K1.inset)
            anchors.verticalCenter: sample.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: Style.space(K1.inset)
            readonly property bool error: preview.status === Image.Error || picker.savePhase === "failed"
            text: error ? picker.strings.t("pictureError") : picker.saving ? picker.strings.t("pictureSaving")
                : picker.choice.startsWith("file:///") ? decodeURIComponent(picker.choice.split("/").pop())
                : picker.strings.t("pickPicture")
            textFormat: Text.PlainText
            maximumLineCount: 2
            elide: Text.ElideMiddle
            wrapMode: Text.Wrap
            color: error ? K1.danger : K1.activeText
            font.family: Style.font.family
            font.pixelSize: Style.font.heading
            font.bold: true
        }

        GridView {
            id: gallery
            Accessible.role: Accessible.List
            Accessible.name: picker.strings.t("settingsAvatar")
            anchors.top: sample.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Style.space(K1.inset)
            visible: !picker.browsing
            clip: true
            activeFocusOnTab: true
            keyNavigationEnabled: false
            boundsBehavior: Flickable.StopAtBounds
            readonly property int columns: Math.max(1, Math.min(6, Math.floor(width / Style.space(56))))
            cellWidth: Math.floor(width / columns)
            cellHeight: Math.min(Style.space(60), Math.max(Style.space(48), Math.floor(height / Math.ceil(count / columns))))
            ScrollBar.vertical: LunaScrollBar {
                lineHeight: gallery.cellHeight
                Accessible.name: gallery.Accessible.name
            }
            model: picker.names
            currentIndex: picker.names.indexOf(picker.choice)
            Keys.onPressed: event => {
                let next = currentIndex
                switch (event.key) {
                case Qt.Key_Left: next--; break
                case Qt.Key_Right: next++; break
                case Qt.Key_Up: if (next >= columns) next -= columns; break
                case Qt.Key_Down: if (next + columns < count) next += columns; break
                case Qt.Key_Home: next = 0; break
                case Qt.Key_End: next = count - 1; break
                case Qt.Key_Space: break
                default: return
                }
                if (currentIndex < 0 && event.key !== Qt.Key_End) next = 0
                picker.moveChoice(next)
                event.accepted = true
            }
            delegate: AbstractButton {
                id: tile
                required property string modelData
                width: gallery.cellWidth
                height: gallery.cellHeight
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                text: picker.strings.t("avatar." + modelData)
                Accessible.id: "avatar." + modelData
                Accessible.name: text
                Accessible.selectable: true
                Accessible.focused: gallery.activeFocus && tile.GridView.isCurrentItem
                LunaTip { visible: tile.hovered || (gallery.activeFocus && tile.GridView.isCurrentItem); text: tile.text }
                Accessible.selected: picker.choice === modelData
                onClicked: {
                    gallery.forceActiveFocus(Qt.MouseFocusReason)
                    picker.choice = modelData
                }
                background: Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(Style.space(56), tile.width - 2, tile.height - 2)
                    height: width
                    color: picker.choice === tile.modelData ? K1.blue : tile.hovered ? K1.hot : K1.paper
                    radius: 3
                    Image {
                        anchors.centerIn: parent
                        width: parent.width - Style.space(8)
                        height: width
                        source: "avatars/" + tile.modelData + ".png"
                    }
                    LunaFocus {
                        anchors.fill: parent
                        anchors.margins: 1
                        visible: gallery.activeFocus && tile.modelData === picker.choice
                        ink: K1.paper
                    }
                }
            }
        }

        Loader {
            active: picker.browsing
            anchors.fill: gallery
            focus: true
            sourceComponent: Item {
                FolderListModel {
                    id: pictures
                    property url returningTo
                    folder: Util.fileUrl(Quickshell.env("HOME"))
                    nameFilters: ["*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif", "*.tif", "*.tiff"]
                    caseSensitive: false
                    showDirsFirst: true
                    onStatusChanged: if (status === FolderListModel.Ready) {
                        const previous = returningTo.toString() ? indexOf(returningTo) : -1
                        returningTo = ""
                        list.currentIndex = count ? Math.max(0, previous) : -1
                        if (previous > 0) list.positionViewAtIndex(previous, ListView.Contain)
                        else list.positionViewAtBeginning()
                    }
                }
                LunaButton {
                    id: up
                    text: picker.strings.t("up")
                    enabled: pictures.status === FolderListModel.Ready && pictures.parentFolder.toString() !== ""
                    onClicked: {
                        pictures.returningTo = pictures.folder
                        pictures.folder = pictures.parentFolder
                        list.forceActiveFocus()
                    }
                }
                Text {
                    id: path
                    Accessible.ignored: true
                    anchors.left: up.right
                    anchors.leftMargin: Style.space(K1.gap)
                    anchors.right: parent.right
                    anchors.verticalCenter: up.verticalCenter
                    elide: Text.ElideLeft
                    textFormat: Text.PlainText
                    text: decodeURIComponent(pictures.folder.toString().slice(7))
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    HoverHandler { id: pathHover }
                    LunaTip { visible: pathHover.hovered && path.truncated; text: path.text }
                }
                ListView {
                    id: list
                    Accessible.role: Accessible.List
                    Accessible.name: path.text
                    anchors.top: up.bottom
                    anchors.topMargin: Style.space(K1.gap)
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    clip: true
                    focus: true
                    activeFocusOnTab: true
                    Component.onCompleted: forceActiveFocus()
                    boundsBehavior: Flickable.StopAtBounds
                    model: pictures
                    function choose() {
                        if (!currentItem || pictures.status !== FolderListModel.Ready) return
                        if (currentItem.fileIsDir) pictures.folder = currentItem.url
                        else picker.choice = currentItem.url
                    }
                    Keys.onReturnPressed: choose()
                    Keys.onEnterPressed: choose()
                    Keys.onSpacePressed: choose()
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Backspace || (event.key === Qt.Key_Up && (event.modifiers & Qt.AltModifier))) {
                            if (up.enabled) up.click()
                            event.accepted = true
                        } else if (count && [Qt.Key_Home, Qt.Key_End, Qt.Key_PageUp, Qt.Key_PageDown].includes(event.key)) {
                            const rows = Math.max(1, Math.floor(height / scrollbar.lineHeight))
                            if (event.key === Qt.Key_Home) currentIndex = 0
                            else if (event.key === Qt.Key_End) currentIndex = count - 1
                            else currentIndex = Math.max(0, Math.min(count - 1,
                                currentIndex + (event.key === Qt.Key_PageUp ? -rows : rows)))
                            positionViewAtIndex(currentIndex, ListView.Contain)
                            event.accepted = true
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        width: parent.width - Style.space(12)
                        visible: !list.count
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                        Accessible.ignored: !visible
                        text: picker.strings.t(pictures.status === FolderListModel.Loading ? "loading" : "emptyPictures")
                        textFormat: Text.PlainText
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        color: K1.muted
                        font.family: Style.font.family
                        font.pixelSize: Style.font.body
                    }
                    ScrollBar.vertical: LunaScrollBar {
                        id: scrollbar
                        lineHeight: Style.space(K1.row)
                        Accessible.name: list.Accessible.name
                    }
                    delegate: LunaSelection {
                        id: row
                        required property int index
                        required property string fileName
                        required property string filePath
                        required property bool fileIsDir
                        readonly property string url: Util.fileUrl(filePath)
                        width: list.width - (scrollbar.visible ? scrollbar.width : 0)
                        height: Style.space(K1.row)
                        readonly property bool current: list.activeFocus && list.currentIndex === index
                        selected: picker.choice === url
                        hovered: mouse.containsMouse || current
                        pressed: mouse.containsPress
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
                        Accessible.role: Accessible.ListItem
                        Accessible.name: fileName
                        Accessible.description: fileIsDir ? picker.strings.t("tipFolder") : ""
                        Accessible.selectable: true
                        Accessible.selected: picker.choice === url
                        Accessible.focused: current
                        Accessible.onPressAction: activate()
                        Accessible.onShowOnScreenAction: list.positionViewAtIndex(index, ListView.Contain)
                        function activate() {
                            if (!visible || !enabled || pictures.status !== FolderListModel.Ready) return
                            list.forceActiveFocus(Qt.MouseFocusReason)
                            list.currentIndex = index
                            list.choose()
                        }
                        LunaFocus {
                            anchors.fill: parent
                            visible: row.current
                            ink: K1.focus
                        }
                        Image {
                            x: Style.space(8)
                            width: Style.space(24)
                            height: width
                            anchors.verticalCenter: parent.verticalCenter
                            source: row.fileIsDir ? picker.locations.folderArtwork(row.filePath) : row.url
                            sourceSize: Qt.size(48, 48)
                            asynchronous: true
                            autoTransform: true
                            fillMode: Image.PreserveAspectFit
                        }
                        Text {
                            id: fileLabel
                            Accessible.ignored: true
                            x: Style.space(40)
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - x
                            text: row.fileName
                            textFormat: Text.PlainText
                            color: row.selected ? K1.selectedText : K1.text
                            elide: Text.ElideRight
                            font.family: Style.font.family
                            font.pixelSize: Style.font.body
                            LunaTip {
                                visible: mouse.containsMouse && fileLabel.truncated
                                text: row.fileName
                            }
                        }
                        MouseArea {
                            id: mouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: row.activate()
                        }
                    }
                }
            }
        }
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Style.space(K1.inset)
        spacing: Style.space(K1.gap)
        LunaButton {
            text: picker.strings.t(picker.browsing ? "back" : "browse")
            onClicked: picker.browsing = !picker.browsing
        }
        LunaButton {
            text: picker.strings.t("changePicture")
            enabled: picker.modified && preview.status === Image.Ready
            primary: true
            onClicked: picker.apply()
        }
        LunaButton {
            text: picker.strings.t("cancel")
            onClicked: picker.dismiss()
        }
    }
}
