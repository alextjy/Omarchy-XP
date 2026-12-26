pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Qt.labs.folderlistmodel
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Column {
    id: page
    required property DesktopPreview preview
    required property var strings
    readonly property var preferences: preview.desktop.preferences
    signal choose(string path)

    function nameFor(fileName) {
        const name = fileName.slice(fileName.lastIndexOf("/") + 1)
        if (fileName.startsWith("/")) return name
        return strings.t("wallpaper." + name, name)
    }

    GridView {
        id: photos
        readonly property int gap: Style.space(width < Style.space(396) ? K1.tight : K1.gap)
        readonly property int columns: Math.max(1, Math.min(7, Math.floor((width + gap) / Style.space(77))))
        readonly property int inset: Math.floor(gap / 2) + Style.space(K1.tight)
        readonly property int photoHeight: Math.round((cellWidth - 2 * inset) * 9 / 16)
        width: parent.width
        height: Math.ceil(count / columns) * cellHeight + Style.space(K1.gap)
        cellWidth: Math.floor(width / columns)
        cellHeight: photoHeight + Style.space(K1.pad) + 2 * inset
        visible: count > 0
        activeFocusOnTab: true
        interactive: false
        keyNavigationEnabled: true
        highlightMoveDuration: 0
        Accessible.role: Accessible.List
        Accessible.name: page.strings.t("wallpaper")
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
            readonly property bool selected: page.preview.photo === fileName
            width: photos.cellWidth
            height: photos.cellHeight
            padding: photos.inset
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
                page.choose(page.preview.backgrounds + "/" + fileName)
            }
            contentItem: Column {
                Image {
                    width: parent.width
                    height: photos.photoHeight
                    source: "wallpaper/thumbnails/" + photo.fileName
                    sourceSize.width: Style.space(200)
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    clip: true
                }
                Text {
                    width: parent.width
                    height: Style.space(K1.pad)
                    text: photo.text
                    textFormat: Text.PlainText
                    Accessible.ignored: true
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.family: Style.font.family
                    font.pixelSize: Style.space(K1.caption)
                    color: photo.selected ? K1.paper : K1.railText
                }
            }
            background: Rectangle {
                anchors.fill: parent
                anchors.margins: Math.floor(photos.gap / 2)
                color: photo.selected ? K1.blue : photo.down ? K1.active : K1.paper
                border.width: photo.selected || photo.hovered ? 2 : 1
                border.color: photo.hovered ? K1.hot : photo.selected ? K1.blue : K1.railBorder
            }
            LunaFocus { anchors.fill: parent; visible: photos.activeFocus && photo.GridView.isCurrentItem }
            LunaTip { visible: photo.hovered; text: photo.text }
        }
    }
    SettingsCheck {
        text: page.strings.t("liveWallpaper")
        checked: page.preferences.liveWallpaper
        onPicked: next => page.preferences.update({liveWallpaper: next})
    }
    PreferenceChoice {
        enabled: page.preferences.liveWallpaper
        caption: page.strings.t("wallpaperOnBattery")
        selection: String(page.preferences.wallpaperBatteryLimit)
        choices: page.preferences.wallpaperLimits.map(limit => {
            const key = limit === 0 ? "wallpaperAlways" : limit === 100 ? "wallpaperStill" : "wallpaperAbove"
            const label = page.strings.t(key)
            return {value: String(limit), label: limit > 0 && limit < 100
                ? label.arg(I18n.formatNumber(limit)) : label}
        })
        onPicked: value => page.preferences.update({wallpaperBatteryLimit: Number(value)})
    }
}
