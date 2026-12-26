pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "../k1/qml/Tokens.js" as K1

ListView {
    id: results
    required property SettingsNavigation navigation
    required property int rightInset
    readonly property var strings: navigation.strings
    model: navigation.results
    currentIndex: navigation.resultIndex
    visible: navigation.searching
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    activeFocusOnTab: count > 0
    keyNavigationEnabled: false
    highlightMoveDuration: 0
    highlightResizeDuration: 0
    Accessible.role: Accessible.List
    Accessible.name: strings.t("settingsSearch")
    Keys.onDownPressed: navigation.moveBy(1)
    Keys.onUpPressed: navigation.moveBy(-1)
    Keys.onReturnPressed: navigation.choose(navigation.results[currentIndex])
    Keys.onEnterPressed: navigation.choose(navigation.results[currentIndex])
    Keys.onSpacePressed: navigation.choose(navigation.results[currentIndex])
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Home) navigation.resultIndex = 0
        else if (event.key === Qt.Key_End) navigation.resultIndex = count - 1
        else return
        event.accepted = true
    }
    ScrollBar.vertical: LunaScrollBar {
        id: bar
        lineHeight: Style.space(K1.row)
        Accessible.name: results.Accessible.name
    }
    delegate: AbstractButton {
        id: hit
        required property int index
        required property var modelData
        readonly property bool selected: ListView.isCurrentItem
        readonly property bool stacked: width < Style.space(410)
        width: results.width - results.rightInset
        height: Math.max(Style.space(K1.row), labels.height + 2 * Style.space(K1.gap))
        text: results.strings.t(modelData.id)
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        Accessible.role: Accessible.ListItem
        Accessible.name: text
        Accessible.description: detail.text
        Accessible.selectable: true
        Accessible.selected: selected
        Accessible.onPressAction: if (visible && enabled) click()
        Accessible.onShowOnScreenAction: results.positionViewAtIndex(index, ListView.Contain)
        onClicked: results.navigation.choose(modelData, Qt.MouseFocusReason)
        background: LunaSelection {
            selected: hit.selected
            hovered: hit.hovered
            pressed: hit.down
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
            LunaFocus { anchors.fill: parent; anchors.margins: 2; visible: results.activeFocus && hit.selected }
        }
        contentItem: Item {
            Image {
                id: icon
                anchors.verticalCenter: parent.verticalCenter
                x: Style.space(K1.gap)
                width: Style.space(K1.pad)
                height: width
                source: "art/" + hit.modelData.icon + ".png"
                mipmap: true
            }
            Item {
                id: labels
                x: icon.x + icon.width + Style.space(K1.inset)
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - Style.space(K1.gap)
                height: hit.stacked ? detail.y + detail.height : Math.max(title.height, detail.height)
                Text {
                    id: title
                    y: hit.stacked ? 0 : Math.round((parent.height - height) / 2)
                    width: !detail.visible || hit.stacked ? parent.width : parent.width - detail.width - Style.space(K1.inset)
                    Accessible.ignored: true
                    text: hit.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: hit.selected ? K1.selectedText : K1.text
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                }
                Text {
                    id: detail
                    visible: !!text
                    x: hit.stacked ? 0 : parent.width - width
                    y: hit.stacked ? title.height + (visible ? Style.space(K1.tight) : 0) : Math.round((parent.height - height) / 2)
                    width: hit.stacked ? parent.width : Math.min(implicitWidth, parent.width * 0.56)
                    height: visible ? implicitHeight : 0
                    Accessible.ignored: true
                    text: hit.modelData.match !== hit.modelData.id
                        ? results.strings.t(hit.modelData.match, hit.modelData.match) : ""
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: K1.muted
                    font.family: Style.font.family
                    font.pixelSize: Style.space(K1.caption)
                }
            }
        }
    }
    Text {
        visible: !results.count
        width: parent.width
        padding: Style.space(K1.inset)
        wrapMode: Text.Wrap
        color: K1.muted
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        text: results.strings.t("settingsEmpty")
        textFormat: Text.PlainText
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
}
