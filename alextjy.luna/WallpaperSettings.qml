pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Qt.labs.folderlistmodel
import qs.Commons

Column {
    id: page
    required property DesktopIcons desktop
    required property var strings
    readonly property var preferences: desktop.preferences
    signal browse()
    signal choose(string path)
    spacing: Style.space(12)
    readonly property bool narrow: width < Style.space(385)

    function nameFor(fileName) {
        const name = fileName.slice(fileName.lastIndexOf("/") + 1)
        if (fileName.startsWith("/")) return name
        return strings.t("wallpaper." + name, name)
    }

    Item {
        width: parent.width
        height: page.narrow ? preview.height + options.height + page.spacing : Math.max(preview.height, options.height)
        DesktopPreview {
            id: preview
            desktop: page.desktop
            width: page.narrow ? Math.min(parent.width, Style.space(240))
                : Math.min(Math.floor(parent.width * 0.55), parent.width - Style.space(208))
            height: Math.round(width * 0.59)
            x: page.narrow ? Math.round((parent.width - width) / 2) : 0
            y: page.narrow ? 0 : Math.round((parent.height - height) / 2)
        }
        Column {
            id: options
            anchors.right: parent.right
            y: page.narrow ? preview.height + page.spacing : Math.round((parent.height - height) / 2)
            width: page.narrow ? parent.width : parent.width - preview.width - Style.space(18)
            spacing: Style.space(6)
            Text {
                id: name
                width: parent.width
                text: page.nameFor(preview.photo)
                textFormat: Text.PlainText
                color: "#153f91"
                font.family: Style.font.family
                font.pixelSize: Style.font.title
                font.bold: true
                elide: Text.ElideMiddle
                HoverHandler { id: hover }
                LunaTip { visible: hover.hovered && name.truncated; text: name.text }
            }
            LunaCheck {
                width: parent.width
                text: page.strings.t("liveWallpaper")
                checked: page.preferences.liveWallpaper
                onPicked: next => page.preferences.update({liveWallpaper: next})
            }
            Column {
                width: parent.width
                enabled: page.preferences.liveWallpaper
                spacing: Style.space(4)
                Text {
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    color: enabled ? "black" : "#77776d"
                    text: page.strings.t("wallpaperOnBattery")
                    Accessible.ignored: true
                }
                InputPicker {
                    width: parent.width
                    Accessible.name: page.strings.t("wallpaperOnBattery")
                    selection: String(page.preferences.wallpaperBatteryLimit)
                    options: page.preferences.wallpaperLimits.map(limit => {
                        const key = limit === 0 ? "wallpaperAlways" : limit === 100 ? "wallpaperStill" : "wallpaperAbove"
                        const label = page.strings.t(key)
                        return {value: String(limit), label: limit > 0 && limit < 100
                            ? label.arg(I18n.formatNumber(limit)) : label}
                    })
                    onChanged: value => page.preferences.update({wallpaperBatteryLimit: Number(value)})
                }
            }
            Item { width: 1; height: Style.space(1) }
            LunaButton {
                text: page.strings.t("background")
                onClicked: page.browse()
            }
        }
    }

    ListView {
        id: photos
        width: parent.width
        height: Style.space(50)
        visible: count > 0
        activeFocusOnTab: true
        orientation: ListView.Horizontal
        interactive: false
        keyNavigationEnabled: true
        highlightMoveDuration: 0
        Accessible.role: Accessible.List
        Accessible.name: page.strings.t("wallpaper")
        spacing: Style.space(5)
        model: FolderListModel {
            folder: Qt.resolvedUrl("wallpaper/thumbnails")
            nameFilters: ["*.webp"]
            showDirs: false
            sortField: FolderListModel.Name
        }
        Keys.onReturnPressed: currentItem?.click()
        Keys.onEnterPressed: currentItem?.click()
        Keys.onSpacePressed: currentItem?.click()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Home) currentIndex = 0
            else if (event.key === Qt.Key_End) currentIndex = count - 1
            else return
            event.accepted = true
        }
        delegate: AbstractButton {
            id: photo
            required property int index
            required property string fileName
            readonly property bool selected: preview.photo === fileName
            width: (photos.width + photos.spacing) / Math.max(1, photos.count) - photos.spacing
            height: photos.height
            padding: 3
            hoverEnabled: true
            focusPolicy: Qt.NoFocus
            text: page.nameFor(fileName)
            Accessible.role: Accessible.ListItem
            Accessible.name: text
            Accessible.selectable: true
            Accessible.onPressAction: if (visible && enabled) click()
            Accessible.selected: selected
            onSelectedChanged: if (selected) photos.currentIndex = index
            onClicked: {
                photos.currentIndex = index
                photos.forceActiveFocus(Qt.MouseFocusReason)
                page.choose(preview.backgrounds + "/" + fileName)
            }
            contentItem: Image {
                source: "wallpaper/thumbnails/" + photo.fileName
                sourceSize.width: Style.space(160)
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                clip: true
            }
            background: Rectangle {
                color: "white"
                border.width: photo.selected ? 3 : photo.hovered ? 2 : 1
                border.color: photo.selected ? "#316ac5" : photo.hovered ? "#ffb42b" : "#99aabd"
            }
            LunaFocus { anchors.fill: parent; visible: photos.activeFocus && photo.ListView.isCurrentItem }
            LunaTip { visible: photo.hovered; text: photo.text }
        }
    }
}
