pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQml.Models
import Quickshell
import qs.Commons
import qs.Ui

// Attach the four Luna bitmap states to the existing control. The trigger
// and popup continue to own focus, keyboard selection and command providers.
Item {
    id: skin
    required property Item control
    readonly property bool slider: control instanceof PanelSlider
    readonly property bool dropdown: control instanceof Dropdown
    readonly property var trigger: slider ? null : find(control, item =>
        item instanceof BorderSurface && "_focused" in item && "_hot" in item)
    readonly property var input: trigger?.children.find(item => item instanceof MouseArea)
    readonly property var label: trigger?.children.find(item => item instanceof Text)
    readonly property var arrow: trigger?.children.find(item => item instanceof Text && item !== label)
    property var popup: null
    onTriggerChanged: locate()
    Component.onCompleted: locate()
    function locate() {
        popup = trigger?.data.find(item => item instanceof Controls.Popup) ?? null
    }
    function find(item, matches) {
        if (!item) return null
        if (matches(item)) return item
        for (const child of item.children) {
            const found = find(child, matches)
            if (found) return found
        }
        return null
    }
    readonly property bool pressed: slider ? !!control?.dragging : !!popup?.visible || !!input?.pressed
    readonly property bool hot: slider ? !!control?._hot : !!trigger?._hot
    readonly property int stateIndex: !control?.enabled ? (slider ? 4 : 3) : pressed ? 2 : hot ? 1 : 0
    readonly property bool selected: !!trigger?.activeFocus && !pressed
    parent: slider ? control : trigger
    anchors.fill: parent
    z: 2

    Binding { target: skin.trigger; property: "radius"; value: 0 }
    Binding { target: skin.trigger; property: "color"; value: skin.enabled ? "#ffffff" : "#ece9d8" }
    Binding { target: skin.trigger; property: "borderSpec"; value: Border.flat(skin.enabled ? "#7f9db9" : "#c9c7ba", 1) }
    Binding { target: skin.arrow ?? null; property: "opacity"; value: 0 }
    Binding { target: skin.dropdown ? skin.label ?? null : null; property: "anchors.leftMargin"; value: Style.space(4) }
    Binding { target: skin.label ?? null; property: "color"; value: skin.enabled ? "#000000" : "#808080" }
    LunaTip {
        visible: skin.hot && !skin.pressed && !!skin.label?.truncated
        text: skin.label?.text ?? ""
    }
    Binding { target: skin.popup?.background ?? null; property: "color"; value: "#ffffff" }
    Binding { target: skin.popup?.background ?? null; property: "radius"; value: 0 }
    Binding { target: skin.popup?.background ?? null; property: "borderSpec"; value: Border.flat("#7f9db9", 1) }
    Binding { target: skin.list; property: "spacing"; value: 0 }
    Binding { target: skin.dropdown ? skin.list : null; property: "snapMode"; value: ListView.SnapToItem }
    Binding {
        target: skin.slider ? null : skin.control
        property: "popupRowHeight"
        value: Math.max(Style.space(19), Style.font.body + Style.space(5))
    }
    FontMetrics {
        id: menuFont
        font.family: Style.font.family
        font.pixelSize: Style.font.body
    }
    // Fit whole rows above or below the field. Settings occupies an
    // overlay that extends behind the taskbar, so use its work area.
    readonly property var menu: {
        const window = trigger?.Window.window
        if (!dropdown || !window || !popup?.visible) return null
        let bottom = window.height
        for (let item = trigger; item; item = item.parent) {
            if (item instanceof LunaDialog) {
                bottom = Math.min(bottom, item.workHeight)
                break
            }
        }
        const point = trigger.mapToItem(null, 0, 0)
        const below = bottom - point.y - trigger.height + 1
        const padding = popup.topPadding + popup.bottomPadding
        const space = Math.max(point.y, below) - padding
        const capacity = Math.max(1, Math.floor(space / control.popupRowHeight))
        const rows = Math.min(8, capacity, control.options.length)
        const height = rows * control.popupRowHeight + padding
        const margin = Style.space(rows < control.options.length ? 26 : 10)
        let width = trigger.width
        for (const option of control.options) {
            const labelWidth = menuFont.advanceWidth(control.optionLabel(option))
            width = Math.max(width, Math.ceil(labelWidth) + margin)
        }
        width = Math.min(width, window.width)
        return {width, height, rows, x: Math.min(0, Math.floor(window.width - point.x - width)),
                y: below >= height ? trigger.height - 1 : 1 - height}
    }
    Binding { target: skin.popup; property: "x"; when: !!skin.menu; value: skin.menu?.x ?? 0 }
    Binding { target: skin.popup; property: "y"; when: !!skin.menu; value: skin.menu?.y ?? 0 }
    Binding { target: skin.popup; property: "width"; when: !!skin.menu; value: skin.menu?.width ?? 0 }
    Binding { target: skin.popup; property: "implicitHeight"; when: !!skin.menu; value: skin.menu?.height ?? 0 }

    Rectangle {
        visible: skin.selected
        anchors { fill: parent; margins: 2; rightMargin: Style.space(20) }
        color: "#316ac5"
        Text {
            anchors.fill: parent
            anchors.leftMargin: Math.max(0, (skin.label?.x ?? 0) - 2)
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
            text: skin.label?.text ?? ""
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            elide: Text.ElideRight
            color: "white"
        }
        LunaFocus { anchors.fill: parent; ink: "white" }
    }
    Image {
        visible: !skin.slider
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; margins: 1 }
        width: Style.space(17)
        source: "art/combo.png"
        sourceClipRect: Qt.rect(0, Math.min(skin.stateIndex, 3) * 16, 15, 16)
        Image {
            anchors.centerIn: parent
            source: "art/combo-arrow.png"
            sourceClipRect: Qt.rect(0, Math.min(skin.stateIndex, 3) * 7, 10, 7)
            width: Style.space(10)
            height: Style.space(7)
            smooth: false
        }
    }
    readonly property var list: popup?.visible ? find(popup.contentItem, item => item instanceof ListView) : null
    // The first scroll can use Omarchy's original row spacing. Position
    // again after the zero-spacing delegates have settled.
    onListChanged: if (dropdown && list) Qt.callLater(alignSelection)
    function alignSelection() {
        if (!list || !menu || list.currentIndex < 0) return
        const first = Math.min(list.count - menu.rows, list.currentIndex - Math.floor(menu.rows / 2))
        list.positionViewAtIndex(Math.max(0, first), ListView.Beginning)
    }
    Loader {
        // A focused popup accepts shortcuts only from its own subtree.
        parent: skin.list ?? skin.trigger
        active: skin.dropdown && (!!skin.trigger?.activeFocus || !!skin.list?.activeFocus)
        sourceComponent: Item {
            id: navigation
            readonly property var list: skin.list
            readonly property int page: Math.max(1, Math.floor((list?.height ?? 0) / skin.control.popupRowHeight) - 1)
            function highlight(index) {
                list.currentIndex = Math.max(0, Math.min(list.count - 1, index))
                list.positionViewAtIndex(list.currentIndex, ListView.Contain)
            }
            Shortcut {
                sequences: ["F4", "Alt+Down", "Alt+Up"]
                autoRepeat: false
                onActivated: skin.control.toggle()
            }
            Shortcut { sequence: "Home"; enabled: !!navigation.list?.count; onActivated: navigation.highlight(0) }
            Shortcut { sequence: "End"; enabled: !!navigation.list?.count; onActivated: navigation.highlight(navigation.list.count - 1) }
            Shortcut {
                sequence: "PgUp"
                enabled: !!navigation.list?.count
                onActivated: navigation.highlight(navigation.list.currentIndex - navigation.page)
            }
            Shortcut {
                sequence: "PgDown"
                enabled: !!navigation.list?.count
                onActivated: navigation.highlight(navigation.list.currentIndex + navigation.page)
            }
        }
    }
    Loader {
        id: scrollbar
        active: !!skin.menu && !!skin.list && skin.list.count > skin.menu.rows
        sourceComponent: LunaScrollBar {
            Accessible.name: skin.control.Accessible.name || skin.label?.text || ""
            parent: skin.list
            anchors { right: parent?.right; top: parent?.top; bottom: parent?.bottom }
            lineHeight: skin.control.popupRowHeight
            snapMode: Controls.ScrollBar.SnapOnRelease
            z: 2
        }
        onLoaded: skin.list.Controls.ScrollBar.vertical = item
    }
    Instantiator {
        model: ScriptModel {
            readonly property var rows: skin.list?.contentItem.children.filter(item =>
                item instanceof Rectangle && "index" in item) ?? []
            function sync() { values = rows }
            onRowsChanged: Qt.callLater(sync)
        }
        delegate: QtObject {
            id: row
            required property var modelData
            readonly property bool current: modelData?.index === skin.list?.currentIndex
            readonly property bool multiple: skin.control instanceof MultiSelect
            property Item option: Item {
                parent: row.modelData
                anchors.fill: parent
                Accessible.role: row.multiple ? Accessible.CheckBox : Accessible.ListItem
                Accessible.name: row.multiple ? row.modelData?.modelData?.label ?? ""
                    : skin.dropdown ? row.caption?.text ?? "" : skin.control.optionLabel(row.modelData?.modelData)
                Accessible.selectable: !row.multiple
                Accessible.selected: !row.multiple && row.current
                Accessible.checkable: row.multiple
                Accessible.checked: row.multiple && !!row.modelData?.selected
                Accessible.onPressAction: activate()
                Accessible.onToggleAction: if (row.multiple) activate()
                function activate() {
                    const list = skin.list
                    const index = row.modelData?.index ?? -1
                    if (!visible || !enabled || !list || index < 0 || index >= list.count) return
                    list.currentIndex = index
                    if (row.multiple) skin.control.toggleValue(row.modelData.modelData.value)
                    else list.selectCurrent()
                }
            }
            readonly property var caption: skin.dropdown ? modelData?.children.find(item => item instanceof Text) ?? null : null
            property Binding left: Binding { target: row.caption; property: "anchors.leftMargin"; value: Style.space(3) }
            property Binding right: Binding { target: row.caption; property: "anchors.rightMargin"; value: Style.space(3) }
            property LunaTip hint: LunaTip {
                parent: row.caption
                visible: !!row.caption?.truncated && !!row.modelData?.children.find(item => item instanceof MouseArea)?.containsMouse
                text: row.caption?.text ?? ""
            }
            property Binding width: Binding {
                target: row.modelData
                when: !!scrollbar.item
                property: "width"
                value: Math.max(0, (skin.list?.width ?? 0) - (scrollbar.item?.width ?? 0))
            }
            readonly property var check: skin.control instanceof MultiSelect
                ? skin.find(modelData, child => child instanceof BorderSurface) : null
            property Binding fill: Binding {
                target: row.modelData
                property: "color"
                value: row.current ? "#316ac5" : "#ffffff"
            }
            function texts(item, result) {
                if (!item || item === check) return
                if (item instanceof Text) result.push(item)
                else for (const child of item.children) texts(child, result)
            }
            property Instantiator labels: Instantiator {
                model: {
                    const result = []
                    row.texts(row.modelData, result)
                    return result
                }
                delegate: Binding {
                    required property var modelData
                    target: modelData
                    property: "color"
                    value: row.current ? "#ffffff" : "#000000"
                }
            }
            property Image mark: Image {
                parent: row.check
                visible: !!row.check
                anchors.centerIn: parent
                width: Style.space(13)
                height: width
                source: "art/checkbox.png"
                sourceClipRect: Qt.rect(0, (row.modelData?.selected ? 4 : 0) * 13, 13, 13)
                z: 2
            }
        }
    }

    Instantiator {
        model: skin.slider ? skin.control?.children.filter(child => child instanceof Rectangle) ?? [] : []
        delegate: Binding {
            required property var modelData
            target: modelData
            property: "opacity"
            value: 0
        }
    }
    Rectangle {
        visible: skin.slider
        anchors.verticalCenter: parent.verticalCenter
        x: Style.space(5)
        width: parent ? parent.width - 2 * x : 0
        height: Style.space(4)
        color: "#f3f1e7"
        border.color: "#9d9c99"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "white" }
    }
    Image {
        visible: skin.slider
        anchors.verticalCenter: parent.verticalCenter
        width: Style.space(11)
        height: Style.space(21)
        x: skin.slider ? Math.round(skin.control.trackX(skin.control.progress) - width / 2) : 0
        source: "art/thumb.png"
        sourceClipRect: Qt.rect(0, skin.stateIndex * 21, 11, 21)
        smooth: false
    }
}
