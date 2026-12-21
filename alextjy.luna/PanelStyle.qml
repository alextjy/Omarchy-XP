pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell
import qs.Ui
import qs.Commons

// Attach artwork and semantic actions only while a native panel is open.
Instantiator {
    id: skin
    required property Item barContent
    required property var preferences
    required property bool locked
    required property bool opened
    required property var panelLoaders

    function selector(item) {
        return item instanceof Dropdown || item instanceof SearchableDropdown ||
            item instanceof MultiSelect || item instanceof PanelSlider
    }

    function caption(item) {
        const label = item?.parent?.children.find(child => child instanceof Text && child.visible && child.text)
        return label?.text ?? ""
    }

    // Audio sliders sit just below a separate heading and percentage row.
    function sliderCaption(item) {
        const row = item?.parent
        const siblings = row?.parent?.children
        const heading = siblings?.[siblings.indexOf(row) - 1]
        return caption(item) || heading?.children.find(child => child.visible && child.text)?.text || ""
    }

    function controls(item, result) {
        if (!item) return
        if (selector(item) || item instanceof TextField || item instanceof Button
            || item instanceof PanelActionButton || item instanceof ToggleSwitch) {
            result.push(item)
            return
        }
        for (const child of item.children) controls(child, result)
    }

    property var windows: []

    // Item.data includes the nonvisual popup windows. Read it on open,
    // outside a binding, then observe just the windows and their contents.
    function collect(item, result) {
        if (!item) return
        for (const child of item.data) {
            if (child instanceof KeyboardPanel || child instanceof PopupCard) result.push(child)
        }
        for (const child of item.children) {
            if (!(child instanceof WidgetButton)) collect(child, result)
        }
    }

    function discover() {
        const result = []
        if (opened) collect(barContent, result)
        if (result.length !== windows.length || result.some((panel, i) => panel !== windows[i]))
            windows = result
    }

    // Retain the panel bindings through close. Each popup owns its input
    // surface and its normal lifetime, including popout hand-offs.
    onOpenedChanged: if (opened) Qt.callLater(discover)
    onBarContentChanged: if (opened) Qt.callLater(discover)

    property Instantiator panels: Instantiator {
        model: skin.windows
        delegate: QtObject {
            id: popup
            required property var modelData
            readonly property bool keyboard: modelData instanceof KeyboardPanel
            readonly property var card: {
                for (let item = modelData?.contentItem[0]; item; item = item.parent)
                    if (item instanceof BorderSurface && "shown" in item) return item
                return null
            }
            property var transform: null
            onCardChanged: transform = keyboard && card ? card.transform[0] : null
            property real fade: 0
            readonly property bool showing: !!modelData?.open
            function show() {
                if (showing) appear.restart()
                else {
                    appear.stop()
                    fade = 0
                }
            }
            onShowingChanged: show()
            Component.onCompleted: {
                if (keyboard && card) transform = card.transform[0]
                show()
            }
            property NumberAnimation appear: NumberAnimation {
                target: popup
                property: "fade"
                from: 0
                to: 1
                duration: Style.duration(200)
            }
            property Binding opacity: Binding { target: popup.card; property: "opacity"; value: popup.fade }
            property Binding scale: Binding { target: popup.card; property: "scale"; value: 1 }
            property Binding horizontal: Binding { target: popup.transform; property: "xScale"; value: 1 }
            property Binding vertical: Binding { target: popup.transform; property: "yScale"; value: 1 }
            // A keyboard panel normally morphs from the previous panel's
            // position. Use its final rectangle from the first frame.
            readonly property var panel: keyboard ? modelData : null
            property Loader calendar: Loader {
                active: popup.panel?.owner?.moduleName === "omarchy.clock" && !!popup.panel.loadedContent
                sourceComponent: CalendarStyle {
                    preferences: skin.preferences
                    active: popup.showing && !skin.locked
                    content: popup.panel.loadedContent
                    availableHeight: popup.panel.availableCardHeight - popup.panel.verticalContentInset
                }
            }
            readonly property var body: panel?.contentItem[0]?.parent ?? null
            readonly property var surface: keyboard ? card : null
            property Binding bodyInk: Binding { target: popup.body; property: "opacity"; value: 1 }
            property Binding left: Binding { target: popup.surface; property: "x"; value: popup.panel?.cardOrigin.x ?? 0 }
            property Binding top: Binding { target: popup.surface; property: "y"; value: popup.panel?.cardOrigin.y ?? 0 }
            property Binding width: Binding { target: popup.surface; property: "width"; value: popup.panel?.contentWidth ?? 0 }
            property Binding height: Binding { target: popup.surface; property: "height"; value: popup.panel?.contentHeight ?? 0 }
        }
    }

    // Plugin Manager moves its card between a layer surface and a tiled
    // window. Watch the live host, including controls created after opening.
    readonly property var controlsInUse: {
        const result = []
        for (const loader of Object.values(panelLoaders ?? {})) {
            const item = loader?.item
            if (item?.opened && item.cardHost) controls(item.cardHost, result)
        }
        for (const panel of windows) {
            if (!panel?.open) continue
            if (panel instanceof KeyboardPanel && panel.loadedContent)
                controls(panel.loadedContent, result)
            else if (panel instanceof PopupCard || !panel.content) {
                for (const content of panel.contentItem) controls(content, result)
            }
        }
        return result
    }

    property Instantiator selectors: Instantiator {
        model: ScriptModel {
            readonly property var current: skin.controlsInUse.filter(item => skin.selector(item))
            function sync() { values = current }
            onCurrentChanged: Qt.callLater(sync)
        }
        delegate: SelectorStyle {
            id: selector
            required property var modelData
            control: modelData
            Item {
                anchors.fill: parent
                readonly property var target: selector.slider ? null : selector.control
                visible: !!target && !skin.locked
                Accessible.ignored: !visible
                Accessible.role: Accessible.ComboBox
                Accessible.name: target?.label || skin.caption(target) || selector.label?.text || ""
                Accessible.description: selector.label?.text ?? ""
                Accessible.expandable: true
                Accessible.expanded: !!selector.popup?.visible
                Accessible.onPressAction: {
                    if (visible && enabled) {
                        selector.trigger?.forceActiveFocus()
                        target.toggle()
                    }
                }
            }
            Item {
                anchors.fill: parent
                readonly property var target: selector.slider ? selector.control : null
                visible: !!target && !skin.locked
                Accessible.ignored: !visible
                Accessible.role: Accessible.Slider
                Accessible.name: skin.sliderCaption(target)
                readonly property real minimumValue: target?.minimum ?? 0
                readonly property real maximumValue: target?.maximum ?? 1
                readonly property real stepSize: target?.step ?? 0
                property real value: target?.liveValue ?? 0
                onValueChanged: {
                    if (!target || value === target.liveValue) return
                    const requested = value
                    value = Qt.binding(() => target?.liveValue ?? 0)
                    adjust(requested)
                }
                Accessible.onIncreaseAction: adjust(value + stepSize)
                Accessible.onDecreaseAction: adjust(value - stepSize)
                function adjust(requested) {
                    if (!visible || !enabled || target.dragging || !Number.isFinite(requested)) return
                    const next = Math.max(minimumValue, Math.min(maximumValue, requested))
                    if (next === target.liveValue) return
                    target.moved(next)
                    target.released(next)
                }
            }
        }
    }

    property Instantiator fields: Instantiator {
        model: ScriptModel {
            readonly property var current: skin.controlsInUse.filter(item => item instanceof TextField)
            function sync() { values = current }
            onCurrentChanged: Qt.callLater(sync)
        }
        delegate: QtObject {
            id: field
            required property var modelData
            readonly property var frame: modelData?.background instanceof BorderSurface ? modelData.background : null
            property Binding fill: Binding {
                target: field.frame
                property: "color"
                value: field.modelData?.enabled ? "#ffffff" : "#ece9d8"
            }
            property Binding border: Binding {
                target: field.frame
                property: "borderSpec"
                value: Border.flat(field.modelData?.activeFocus ? "#316ac5" : "#7f9db9", 1)
            }
            property Binding corners: Binding { target: field.frame; property: "radius"; value: 0 }
            property Binding highlight: Binding { target: field.modelData; property: "selectionColor"; value: "#316ac5" }
            property Binding selected: Binding { target: field.modelData; property: "selectedTextColor"; value: "#ffffff" }
            property Binding prompt: Binding { target: field.modelData; property: "placeholderTextColor"; value: "#77776d" }
        }
    }

    model: ScriptModel {
        readonly property var current: skin.controlsInUse.filter(item => !skin.selector(item) && !(item instanceof TextField))
        function sync() { values = current }
        onCurrentChanged: Qt.callLater(sync)
    }

    delegate: Item {
        id: decoration
        required property var modelData
        readonly property bool toggle: modelData instanceof ToggleSwitch
        readonly property bool button: modelData instanceof Button
        readonly property var input: modelData?.children.find(child => child instanceof MouseArea)
        readonly property bool held: !!input?.pressed
        readonly property bool hot: !!input?.containsMouse || !!modelData?.hasCursor
        parent: modelData
        anchors.fill: parent
        z: toggle ? 1 : -1

        readonly property var owner: toggle && !modelData?.interactive && modelData?.parent?.parent instanceof Toggle
            ? modelData.parent.parent : modelData
        Accessible.role: toggle ? Accessible.CheckBox : Accessible.Button
        property var tip: null
        onOwnerChanged: tip = owner?.data.find(child => child instanceof PanelToolTip) ?? null
        Accessible.name: owner?.label || owner?.tooltipText || tip?.text || owner?.text || skin.caption(owner)
        Accessible.ignored: skin.locked || !visible || !Accessible.name
            || (owner instanceof ToggleSwitch && !owner.interactive)
        Accessible.checkable: toggle
        Accessible.checked: toggle && !!modelData?.checked
        Accessible.onPressAction: activate()
        Accessible.onToggleAction: if (toggle) activate()
        function activate() {
            if (Accessible.ignored || !enabled || !owner || owner.busy) return
            if (owner instanceof ToggleSwitch) {
                if (owner.interactive) owner.toggled()
            } else {
                if (owner.focusable) owner.forceActiveFocus()
                owner.clicked()
            }
        }

        Binding {
            target: decoration.toggle ? null : decoration.modelData
            property: "color"
            value: "transparent"
        }
        Binding {
            target: decoration.toggle ? null : decoration.modelData
            property: "borderSpec"
            value: Border.none()
        }
        Binding {
            target: decoration.button ? decoration.modelData : null
            property: "scale"
            value: 1
        }
        ButtonFace {
            visible: !decoration.toggle
            anchors.fill: parent
            available: decoration.enabled
            down: decoration.held || (decoration.button && !!decoration.modelData?.selected)
            hot: decoration.hot
            primary: !!decoration.modelData?.activeFocus || (decoration.button && !!decoration.modelData?.active)
        }

        Instantiator {
            model: decoration.toggle && decoration.modelData
                ? decoration.modelData.children.filter(child => child instanceof BorderSurface) : []
            delegate: Binding {
                required property var modelData
                target: modelData
                property: "visible"
                value: false
            }
        }
        Image {
            visible: decoration.toggle
            width: Style.space(13)
            height: width
            anchors.centerIn: parent
            source: "art/checkbox.png"
            readonly property int frame: (decoration.toggle && decoration.modelData?.checked ? 4 : 0)
                + (!decoration.enabled ? 3 : decoration.held ? 2 : decoration.hot ? 1 : 0)
            sourceClipRect: Qt.rect(0, frame * 13, 13, 13)
            smooth: false
        }
    }
}
