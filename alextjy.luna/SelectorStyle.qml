pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQml.Models
import Quickshell
import qs.Commons
import qs.Ui
import "../k1/qml" as Kit
import "../k1/qml/Tokens.js" as K1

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
    readonly property bool selected: !!trigger?.activeFocus && !pressed
    parent: slider ? control : trigger
    anchors.fill: parent
    z: 2

    Binding { target: skin.trigger; property: "radius"; value: 0 }
    Binding { target: skin.trigger; property: "color"; value: skin.enabled ? K1.paper : K1.dialog }
    Binding { target: skin.trigger; property: "borderSpec"; value: Border.flat(skin.enabled ? K1.field : K1.line, 1) }
    Binding { target: skin.arrow ?? null; property: "opacity"; value: 0 }
    Binding { target: skin.dropdown ? skin.label ?? null : null; property: "anchors.leftMargin"; value: Style.space(K1.tight) }
    Binding { target: skin.label ?? null; property: "color"; value: skin.enabled ? K1.text : K1.disabled }
    LunaTip {
        visible: skin.hot && !skin.pressed && !!skin.label?.truncated
        text: skin.label?.text ?? ""
    }
    Binding { target: skin.popup?.background ?? null; property: "color"; value: K1.paper }
    Binding { target: skin.popup?.background ?? null; property: "radius"; value: 0 }
    Binding { target: skin.popup?.background ?? null; property: "borderSpec"; value: Border.flat(K1.field, 1) }
    Binding { target: skin.list; property: "spacing"; value: 0 }
    Binding { target: skin.dropdown ? skin.list : null; property: "snapMode"; value: ListView.SnapToItem }
    Binding {
        target: skin.slider ? null : skin.control
        property: "popupRowHeight"
        value: Math.max(Style.space(K1.buttonHeight), Style.font.body + Style.space(K1.gap))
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
        anchors { fill: parent; margins: 2; rightMargin: Style.space(K1.group + K1.tight) }
        color: K1.mark
        Text {
            anchors.fill: parent
            anchors.leftMargin: Math.max(0, (skin.label?.x ?? 0) - 2)
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
            text: skin.label?.text ?? ""
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            elide: Text.ElideRight
            color: K1.selectedText
        }
        LunaFocus { anchors.fill: parent; ink: K1.focus }
    }
    Kit.DropArrow {
        visible: !skin.slider
        metrics: Style
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; margins: 1 }
        down: skin.pressed
        hot: skin.hot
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
            property Binding left: Binding { target: row.caption; property: "anchors.leftMargin"; value: Style.space(K1.tight) }
            property Binding right: Binding { target: row.caption; property: "anchors.rightMargin"; value: Style.space(K1.tight) }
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
                value: row.current ? K1.mark : K1.paper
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
                    value: row.current ? K1.selectedText : K1.text
                }
            }
            property Kit.CheckMark mark: Kit.CheckMark {
                parent: row.check
                visible: !!row.check
                metrics: Style
                anchors.centerIn: parent
                checked: !!row.modelData?.selected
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
    Kit.SliderFace {
        visible: skin.slider
        anchors.fill: parent
        metrics: Style
        down: skin.pressed
        hot: skin.hot
        focused: !!skin.control?.activeFocus
        centerX: skin.slider ? skin.control.trackX(skin.control.progress) : 0
    }
}
