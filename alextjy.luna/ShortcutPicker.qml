pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "ApplicationSearch.js" as Applications

LunaDialog {
    id: picker
    Keys.onEscapePressed: {
        if (filter.text.length) clearSearch()
        else dismiss()
    }
    required property var pinned
    required property var appLibrary
    required property bool saveError
    property var additions: []
    property var removals: []
    readonly property bool modified: additions.length > 0 || removals.length > 0
    signal chosen(var additions, var removals)
    text: strings.t("choose")

    readonly property var available: DesktopEntries.applications.values
        .filter(app => !app.noDisplay && app.name && app.id !== "luna-files")
        .sort((a, b) => a.name.localeCompare(b.name))
    readonly property var searchIndex: Applications.buildIndex(available)
    readonly property var matches: filter.text.trim() ? Applications.search(searchIndex, filter.text) : available

    // Size for the full library, so searching never moves the dialog or
    // its action buttons. Small screens page instead of shrinking icons.
    readonly property int gap: Style.space(K1.inset)
    readonly property int cellWidth: Style.space(104)
    readonly property int cellHeight: Style.space(50) + Math.ceil(labelMetrics.height * 2)
    readonly property int chromeHeight: caption.height + filter.height + footer.height + gap * 4 + 6
    readonly property int preferredWidth: 2 * gap + 6 + cellWidth * Math.min(7, Math.max(4, available.length))
    readonly property int columns: Math.max(1, Math.floor((width - 2 * gap - 6) / cellWidth))
    readonly property int preferredRows: Math.max(1, Math.min(6, Math.ceil(available.length / columns)))
    readonly property int preferredHeight: chromeHeight + cellHeight * preferredRows
    readonly property int rows: Math.max(1, Math.min(preferredRows,
        Math.floor((height - chromeHeight) / (cellHeight - Style.space(8)))))
    readonly property int pageSize: columns * rows
    readonly property int pageCount: Math.max(1, Math.ceil(matches.length / pageSize))
    readonly property int checkedCount: available.filter(app => isChecked(app.id)).length
    property int selection: 0
    readonly property int page: Math.floor(selection / pageSize)
    readonly property var shown: matches.slice(page * pageSize, (page + 1) * pageSize)
    onMatchesChanged: selection = 0

    FontMetrics {
        id: labelMetrics
        font.family: Style.font.family
        font.pixelSize: Style.font.body
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: {
            filter.forceActiveFocus(Qt.ShortcutFocusReason)
            filter.selectAll()
        }
    }

    function clearSearch() {
        filter.clear()
        filter.forceActiveFocus()
    }

    function isChecked(id) {
        return additions.includes(id) || (pinned.includes(id) && !removals.includes(id))
    }

    function toggle(app) {
        if (!app) return
        const id = app.id
        const check = !isChecked(id)
        additions = additions.filter(value => value !== id)
        removals = removals.filter(value => value !== id)
        if (check && !pinned.includes(id)) additions = additions.concat(id)
        if (!check && pinned.includes(id)) removals = removals.concat(id)
    }

    function select(index) {
        selection = Math.max(0, Math.min(matches.length - 1, index))
    }

    function turn(delta) {
        const next = page + delta
        if (next >= 0 && next < pageCount) select(selection + delta * pageSize)
    }

    function confirm() {
        if (modified) chosen(additions, removals)
        else toggle(matches[selection])
    }

    function navigate(event) {
        switch (event.key) {
        case Qt.Key_PageUp: turn(-1); break
        case Qt.Key_PageDown: turn(1); break
        case Qt.Key_Home: select(0); break
        case Qt.Key_End: select(matches.length - 1); break
        case Qt.Key_Left: select(selection - 1); break
        case Qt.Key_Right: select(selection + 1); break
        case Qt.Key_Down:
            if (Math.floor(selection / columns) < Math.floor((matches.length - 1) / columns)) select(selection + columns)
            break
        case Qt.Key_Up:
            if (selection >= columns) select(selection - columns)
            break
        case Qt.Key_Space: toggle(matches[selection]); break
        default: return
        }
        event.accepted = true
    }

    LunaSearchField {
        id: filter
        strings: picker.strings
        anchors.top: picker.caption.bottom
        anchors.left: parent.left
        anchors.right: navigation.visible ? navigation.left : parent.right
        anchors.margins: picker.gap
        placeholderText: picker.strings.t("find")
        onClearRequested: picker.clearSearch()
        Component.onCompleted: forceActiveFocus()
        Keys.priority: Keys.BeforeItem
        KeyNavigation.tab: apps
        Keys.onPressed: event => {
            if (inputMethodComposing) return
            if (event.key === Qt.Key_Space && !(event.modifiers & Qt.ControlModifier)) return
            if (text.length && (event.key === Qt.Key_Home || event.key === Qt.Key_End)) return
            if (event.key === Qt.Key_Left && (cursorPosition > 0 || selectedText)) return
            if (event.key === Qt.Key_Right && (cursorPosition < text.length || selectedText)) return
            picker.navigate(event)
        }
        onAccepted: {
            if (!text.length) return picker.confirm()
            if (!picker.matches.length) return
            picker.toggle(picker.matches[picker.selection])
            apps.forceActiveFocus(Qt.TabFocusReason)
        }
    }

    component PageButton: LunaButton {
        focusPolicy: Qt.TabFocus
    }

    Row {
        id: navigation
        visible: picker.pageCount > 1
        readonly property bool compact: picker.width < Style.space(474)
        anchors.right: parent.right
        anchors.rightMargin: picker.gap
        anchors.verticalCenter: filter.verticalCenter
        spacing: Style.space(K1.gap)
        PageButton {
            text: navigation.compact ? "‹" : picker.strings.t("previous")
            width: navigation.compact ? filter.height : implicitWidth
            height: filter.height
            Accessible.name: picker.strings.t("previous")
            enabled: picker.page > 0
            onClicked: picker.turn(-1)
        }
        Text {
            height: filter.height
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            Accessible.ignored: !visible
            width: pageMetrics.advanceWidth
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: (picker.page + 1) + " / " + picker.pageCount
            color: K1.text
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            TextMetrics {
                id: pageMetrics
                font: labelMetrics.font
                text: picker.pageCount + " / " + picker.pageCount
            }
        }
        PageButton {
            text: navigation.compact ? "›" : picker.strings.t("next")
            width: navigation.compact ? filter.height : implicitWidth
            height: filter.height
            Accessible.name: picker.strings.t("next")
            enabled: picker.page + 1 < picker.pageCount
            onClicked: picker.turn(1)
        }
    }

    Rectangle {
        anchors.top: filter.bottom
        anchors.bottom: footer.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: picker.gap
        color: K1.paper
        border.color: K1.field
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.NoButton
            onWheel: event => {
                const delta = event.angleDelta.y || event.angleDelta.x
                if (delta) picker.turn(delta < 0 ? 1 : -1)
            }
        }
        Text {
            anchors.centerIn: parent
            visible: !picker.matches.length
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            Accessible.ignored: !visible
            text: picker.strings.t("empty")
            textFormat: Text.PlainText
            color: K1.muted
            font.family: Style.font.family
            font.pixelSize: Style.font.body
        }
        Grid {
            id: apps
            Accessible.role: Accessible.List
            Accessible.name: picker.text
            Accessible.onPreviousPageAction: picker.turn(-1)
            Accessible.onNextPageAction: picker.turn(1)
            anchors.fill: parent
            anchors.margins: 3
            columns: picker.columns
            activeFocusOnTab: picker.matches.length > 0
            clip: true
            Keys.onPressed: event => picker.navigate(event)
            Keys.onReturnPressed: picker.confirm()
            Keys.onEnterPressed: picker.confirm()
            Repeater {
                model: picker.shown
                delegate: LunaSelection {
                    id: cell
                    required property var modelData
                    required property int index
                    readonly property bool current: picker.selection % picker.pageSize === index
                    readonly property bool checked: picker.isChecked(modelData.id)
                    width: Math.floor(apps.width / apps.columns)
                    height: Math.floor(apps.height / picker.rows)
                    radius: 3
                    selected: checked
                    pressed: mouse.containsPress
                    hovered: mouse.containsMouse
                    border.color: current && filter.activeFocus ? K1.blue : "transparent"
                    Accessible.role: Accessible.CheckBox
                    Accessible.id: "shortcut.app." + cell.modelData.id
                    Accessible.name: name.text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.focused: current && apps.activeFocus
                    Accessible.onPressAction: choose()
                    Accessible.onToggleAction: choose()
                    function choose() {
                        if (!visible || !enabled) return
                        picker.select(picker.page * picker.pageSize + index)
                        picker.toggle(modelData)
                        apps.forceActiveFocus(Qt.MouseFocusReason)
                    }
                    LunaFocus {
                        visible: cell.current && apps.activeFocus
                        anchors.fill: parent
                        anchors.margins: 2
                        ink: K1.text
                    }
                    AppIcon {
                        id: icon
                        appLibrary: picker.appLibrary
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Math.max(3, Math.floor((parent.height - width - 2 * labelMetrics.height) / 2))
                        width: Math.max(0, Math.floor(Math.min(Style.space(32),
                            parent.height - labelMetrics.height - 8, parent.width - 4)))
                        entry: cell.modelData
                    }
                    Text {
                        id: name
                        Accessible.ignored: true
                        anchors.top: icon.bottom
                        anchors.topMargin: Style.space(K1.tight)
                        width: parent.width - Style.space(8)
                        anchors.horizontalCenter: parent.horizontalCenter
                        height: Math.max(0, parent.height - y)
                        text: cell.modelData.name
                        textFormat: Text.PlainText
                        horizontalAlignment: Text.AlignHCenter
                        color: cell.checked ? K1.activeText : K1.text
                        maximumLineCount: height >= 2 * labelMetrics.height ? 2 : 1
                        wrapMode: Text.Wrap
                        elide: Text.ElideRight
                        font: labelMetrics.font
                    }
                    Image {
                        visible: cell.checked || mouse.containsMouse || cell.current
                        x: parent.width - width - Style.space(K1.tight)
                        y: Style.space(K1.tight)
                        width: Style.space(13)
                        height: width
                        source: "../k1/controls/checkbox.png"
                        readonly property int frame: (cell.checked ? 4 : 0) + (mouse.containsPress ? 2 : mouse.containsMouse ? 1 : 0)
                        sourceClipRect: Qt.rect(0, frame * 13, 13, 13)
                        smooth: false
                    }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: cell.choose()
                    }
                    LunaTip {
                        visible: mouse.containsMouse && name.truncated
                        text: cell.modelData.name
                    }
                }
            }
        }
    }

    Item {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: picker.gap
        height: controls.height

        Text {
            anchors.left: parent.left
            anchors.right: controls.left
            anchors.rightMargin: Style.space(K1.gap)
            anchors.verticalCenter: parent.verticalCenter
            text: picker.saveError ? picker.strings.t("writeError")
                : picker.modified ? picker.strings.t("shortcutChanges").arg(I18n.formatNumber(picker.additions.length))
                    .arg(I18n.formatNumber(picker.removals.length))
                : picker.strings.tn("shortcutCount", picker.available.length).arg(I18n.formatNumber(picker.checkedCount))
                    .arg(I18n.formatNumber(picker.available.length))
            Accessible.role: picker.saveError ? Accessible.AlertMessage : Accessible.StaticText
            Accessible.name: text
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: picker.saveError ? K1.danger : K1.railText
            elide: Text.ElideRight
        }
        Row {
            id: controls
            anchors.right: parent.right
            spacing: Style.space(K1.gap)
            PageButton {
                primary: true
                text: picker.strings.t("ok")
                enabled: picker.modified
                onClicked: picker.chosen(picker.additions, picker.removals)
            }
            PageButton {
                text: picker.strings.t("cancel")
                onClicked: picker.dismiss()
            }
        }
    }
}
