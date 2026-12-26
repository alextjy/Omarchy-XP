pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "../k1/qml/Tokens.js" as K1

SettingsSection {
    id: panel
    required property var host
    visible: host.page === "omarchyPlugins"
    showHeading: false
    title: host.strings.t("omarchyPlugins")
    property string selectedId: ""
    readonly property var rows: {
        const query = filter.text.trim().toLowerCase()
        const plugins = control.snapshot ?? []
        return query ? plugins.filter(plugin => plugin.name.toLowerCase().includes(query)
            || plugin.id.toLowerCase().includes(query)) : plugins
    }
    readonly property var selected: rows[list.currentIndex]
    readonly property bool editable: control.ready && !host.modified && control.snapshot !== null

    function select(index) {
        if (!rows[index]) return
        selectedId = rows[index].id
        list.positionViewAtIndex(index, ListView.Contain)
    }

    function act(action) {
        if (!editable || !selected?.actions.includes(action)) return
        const question = action === "remove" ? "remove." + selected.source : "confirm." + action
        control.request({action, id: selected.id, token: selected.token}, question, selected.id,
                        "omarchy." + action)
    }

    component Label: Text {
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: K1.text
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignVCenter
    }

    contentItem: Column {
        spacing: Style.space(K1.gap)
        OmarchyControl {
            id: control
            host: panel.host
            page: "plugins"
            hint: host.strings.t(host.modified ? "omarchy.drafts" : "omarchy.pluginHint")
            onCompleted: (action, added) => {
                if (action === "add") {
                    panel.selectedId = added
                    url.clear()
                    filter.clear()
                }
            }
        }
        LunaSearchField {
            id: filter
            width: parent.width
            strings: panel.host.strings
            placeholderText: strings.t("omarchy.find")
            onClearRequested: clear()
            Keys.onEscapePressed: event => {
                if (text) clear()
                else event.accepted = false
            }
            Keys.onDownPressed: if (list.count) list.forceActiveFocus(Qt.TabFocusReason)
        }
        Rectangle {
            id: table
            readonly property int line: Style.space(K1.row)
            width: parent.width
            height: line * 6 + 2
            color: K1.paper
            border.color: K1.field
            ListView {
                id: list
                anchors.fill: parent
                anchors.margins: 1
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                enabled: count > 0
                keyNavigationEnabled: false
                model: panel.rows
                currentIndex: count ? Math.max(0, panel.rows.findIndex(row => row.id === panel.selectedId)) : -1
                onModelChanged: Qt.callLater(revealSelection)
                function revealSelection() {
                    if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                }
                Accessible.role: Accessible.List
                Accessible.name: panel.title
                Keys.onPressed: event => {
                    if (event.modifiers & Qt.ControlModifier) return
                    switch (event.key) {
                    case Qt.Key_Up: panel.select(currentIndex - 1); break
                    case Qt.Key_Down: panel.select(currentIndex + 1); break
                    case Qt.Key_Home: panel.select(0); break
                    case Qt.Key_End: panel.select(count - 1); break
                    case Qt.Key_PageUp: panel.select(Math.max(currentIndex - 5, 0)); break
                    case Qt.Key_PageDown: panel.select(Math.min(currentIndex + 5, count - 1)); break
                    default: return
                    }
                    event.accepted = true
                }
                ScrollBar.vertical: LunaScrollBar {
                    id: bar
                    lineHeight: table.line
                    Accessible.name: panel.title
                }
                delegate: LunaSelection {
                    id: row
                    required property var modelData
                    required property int index
                    selected: ListView.isCurrentItem
                    width: list.width - (bar.visible ? bar.width : 0)
                    height: table.line
                    pressed: hit.containsPress
                    hovered: hit.containsMouse
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
                    Accessible.role: Accessible.ListItem
                    Accessible.selectable: true
                    Accessible.selected: selected
                    Accessible.name: name.text + " " + modelData.id + " " + status.text
                    Accessible.onPressAction: activate()
                    Accessible.onShowOnScreenAction: list.positionViewAtIndex(index, ListView.Contain)
                    function activate() {
                        if (!enabled || !visible || index < 0) return
                        list.forceActiveFocus(Qt.MouseFocusReason)
                        panel.select(index)
                    }
                    Label {
                        id: name
                        Accessible.ignored: true
                        anchors { left: parent.left; right: status.left; margins: Style.space(K1.gap) }
                        height: parent.height
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        text: row.modelData.name
                        color: row.selected ? K1.selectedText : K1.text
                    }
                    Label {
                        id: status
                        Accessible.ignored: true
                        anchors { right: parent.right; rightMargin: Style.space(K1.gap) }
                        height: parent.height
                        font.pixelSize: Style.space(K1.caption)
                        text: panel.host.strings.t(row.modelData.enabled ? "omarchy.enabled" : "omarchy.disabled")
                        color: row.selected ? K1.selectedText : row.modelData.enabled ? K1.success : K1.muted
                    }
                    LunaFocus { visible: row.selected && list.activeFocus; anchors.fill: parent; ink: K1.focus }
                    MouseArea {
                        id: hit
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: row.activate()
                    }
                }
            }
            Label {
                anchors { fill: list; margins: Style.space(K1.gap) }
                horizontalAlignment: Text.AlignHCenter
                visible: !list.count && !control.busy && !!control.snapshot
                text: panel.host.strings.t(filter.text.trim() ? "omarchy.noMatch" : "omarchy.empty")
            }
        }
        Column {
            width: parent.width
            spacing: Style.space(K1.tight)
            visible: !!panel.selected
            Label {
                width: parent.width
                font.bold: true
                text: panel.selected?.name ?? ""
            }
            Label {
                width: parent.width
                color: K1.muted
                text: {
                    const plugin = panel.selected
                    if (!plugin) return ""
                    const labels = [plugin.id, panel.host.strings.t("omarchy.source." + plugin.source)]
                    if (plugin.version) labels.push(panel.host.strings.t("omarchy.version").arg(plugin.version))
                    return labels.join(" · ")
                }
            }
            Label {
                width: parent.width
                visible: !panel.selected?.actions.length
                text: panel.host.strings.t("omarchy.managed")
            }
            Flow {
                width: parent.width
                spacing: Style.space(K1.gap)
                Repeater {
                    model: panel.selected?.actions ?? []
                    delegate: LunaButton {
                        required property string modelData
                        enabled: panel.editable
                        width: Math.min(implicitWidth, parent.width)
                        text: panel.host.strings.t("omarchy." + modelData)
                        Accessible.description: panel.selected?.id ?? ""
                        onClicked: panel.act(modelData)
                    }
                }
            }
        }
        Rectangle { width: parent.width; height: 1; color: K1.rule }
        Flow {
            id: add
            width: parent.width
            spacing: Style.space(K1.gap)
            LunaField {
                id: url
                width: add.width - install.width < Style.space(190)
                    ? add.width : add.width - install.width - add.spacing
                height: Style.space(K1.buttonHeight)
                enabled: panel.editable
                maximumLength: 512
                placeholderText: panel.host.strings.t("omarchy.gitUrl")
                Accessible.name: placeholderText
                onAccepted: if (install.enabled) install.click()
            }
            LunaButton {
                id: install
                width: Math.min(implicitWidth, add.width)
                text: panel.host.strings.t("omarchy.add")
                enabled: panel.editable && !!url.text.trim()
                onClicked: control.request({action: "add", url: url.text.trim()}, "confirm.add",
                                           url.text.trim(), "omarchy.add")
            }
        }
    }
}
