pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "qml" as Kit
import "qml/Tokens.js" as K1

Window {
    id: studio
    title: "K1  " + t("组件库", "元件庫", "Component library")
    width: Math.min(904, Screen.desktopAvailableWidth)
    height: Math.min(628, Screen.desktopAvailableHeight)
    minimumWidth: 360
    minimumHeight: 320
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint

    readonly property string language: {
        const flag = Qt.application.arguments.find(arg => ["--zh-CN", "--zh-TW", "--en"].includes(arg))
        return flag ? flag.slice(2) : Qt.locale().name.replace("_", "-")
    }
    function t(cn, tw, en) {
        if (/^zh-(TW|HK|MO|Hant)/i.test(language)) return tw
        return language.startsWith("zh") ? cn : en
    }
    readonly property string closeText: t("关闭", "關閉", "Close")
    readonly property string clearText: t("清除", "清除", "Clear")
    readonly property bool compact: width < 620
    readonly property var sections: [
        { name: t("图标", "圖示", "Icons"), icon: "palette" },
        { name: t("控件", "控制項", "Controls"), icon: "gear" },
        { name: t("文字", "文字", "Typography"), icon: "font" },
        { name: t("间距", "間距", "Spacing"), icon: "display" },
        { name: t("动效", "動效", "Motion"), icon: "play" }
    ]
    property int current: 0
    property string previewName: "files"
    property point taskOffset: Qt.point(0, 0)
    property Item focusSource
    property string panel: ""
    readonly property bool modal: preview.opened || panel.length > 0
    readonly property var featured: ["files", "folder", "network", "proxy", "theme", "shelf",
        "home", "documents", "pictures", "audio", "video", "bin", "pc", "phone", "drive", "wifi",
        "bluetooth", "star", "calendar", "clock", "pad", "tasks", "clip", "pin"]
    function navigate(index) {
        current = (index + sections.length) % sections.length
        nav.itemAt(current)?.forceActiveFocus(Qt.TabFocusReason)
    }
    function openIcon(name, bounds, restoring = false) {
        if (preview.item && !restoring) preview.item.offset = Qt.point(0, 0)
        focusSource = activeFocusItem
        previewName = name
        preview.minimized = restoring
        preview.sourceBounds = bounds
        preview.opened = true
        if (preview.item && restoring) preview.item.offset = taskOffset
        preview.item?.forceActiveFocus()
    }
    function restore() {
        openIcon("window", task.mapToItem(null, 0, 0, task.width, task.height), true)
    }
    function slide(edge) {
        focusSource = activeFocusItem
        panel = edge
        panels.forceActiveFocus()
    }
    function dismiss() {
        preview.opened = false
        panel = ""
        if (focusSource?.visible) focusSource.forceActiveFocus()
        focusSource = null
    }
    function copyName(name) {
        clipboard.text = name
        clipboard.selectAll()
        clipboard.copy()
        copied.restart()
    }

    Shortcut { sequence: "Ctrl+Tab"; enabled: !studio.modal; onActivated: studio.navigate(studio.current + 1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: !studio.modal; onActivated: studio.navigate(studio.current - 1) }
    Shortcut {
        sequences: [StandardKey.Find]
        enabled: !studio.modal
        onActivated: {
            studio.current = 0
            filter.forceActiveFocus()
            filter.selectAll()
        }
    }
    Shortcut { sequence: "Escape"; enabled: studio.modal; onActivated: studio.dismiss() }
    TextEdit { id: clipboard; visible: false; textFormat: TextEdit.PlainText }
    Timer { id: copied; interval: 1100 }
    component Label: Text {
        color: K1.text
        textFormat: Text.PlainText
        font.family: Kit.Theme.font.family
        font.pixelSize: Kit.Theme.font.body
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    Kit.DialogFrame {
        anchors.fill: parent
        text: studio.title
        workHeight: studio.height
        systemWindow: true
        closeLabel: studio.closeText
        onDismiss: studio.close()
        Item {
            id: client
            anchors { fill: parent; margins: K1.frameEdge; topMargin: K1.frameHeight }
            clip: true
            enabled: !studio.modal
            Kit.Rail {
                id: rail
                height: parent.height
                width: studio.compact ? K1.touch : K1.rail
                Column {
                    y: K1.gap
                    width: parent.width - 1
                    Accessible.role: Accessible.PageTabList
                    Accessible.name: studio.title
                    Repeater {
                        id: nav
                        model: studio.sections
                        delegate: Kit.NavigationItem {
                            required property var modelData
                            required property int index
                            objectName: "section-" + index
                            width: parent.width
                            artwork: Kit.Icons.source(modelData.icon, 20)
                            text: modelData.name
                            iconOnly: studio.compact
                            selected: index === studio.current
                            detail: index === 0 ? Kit.Icons.names.length.toString() : ""
                            onClicked: studio.current = index
                            Keys.onUpPressed: studio.navigate(index - 1)
                            Keys.onDownPressed: studio.navigate(index + 1)
                        }
                    }
                }
            }
            Kit.Page { id: pane; navigation: rail }
            Kit.PageHeader {
                id: header
                page: pane
                compact: studio.compact
                Kit.Heading {
                    x: pane.inset
                    height: parent.height
                    width: (filter.visible ? filter.x - K1.gap : parent.width - x) - x
                    text: studio.sections[studio.current].name
                }
                Kit.SearchField {
                    id: filter
                    objectName: "search"
                    visible: studio.current === 0
                    anchors { right: parent.right; rightMargin: pane.inset; verticalCenter: parent.verticalCenter }
                    width: Math.min(228, header.innerWidth * 0.64)
                    clearLabel: studio.clearText
                    placeholderText: studio.t("查找图标", "尋找圖示", "Find an icon")
                    onClearRequested: clear()
                    Keys.onEscapePressed: clear()
                    onAccepted: if (grid.count) grid.forceActiveFocus(Qt.TabFocusReason)
                }
            }
            Kit.IconGrid {
                id: grid
                objectName: "icons"
                visible: studio.current === 0
                anchors { top: header.bottom; bottom: footer.top; left: pane.left; right: pane.right }
                names: order.currentIndex === 1 ? Kit.Icons.names
                    : studio.featured.concat(Kit.Icons.names.filter(name => !studio.featured.includes(name)))
                inset: pane.inset
                query: filter.text
                compact: density.checked
                labels: labels.checked
                onCurrentIndexChanged: copied.stop()
                onPreview: (name, bounds) => studio.openIcon(name, bounds)
                Label {
                    visible: grid.count === 0
                    anchors.centerIn: parent
                    text: studio.t("没有匹配的图标", "沒有符合的圖示", "No matching icons")
                    color: K1.muted
                }
            }
            Flickable {
                id: scroll
                visible: studio.current !== 0
                anchors { top: header.bottom; bottom: footer.top; left: pane.left; right: pane.right }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                contentHeight: content.height + 2 * content.y
                ScrollBar.vertical: Kit.ScrollBar { id: scrollbar }
                Connections {
                    target: studio
                    function onCurrentChanged() { scroll.contentY = 0 }
                    function onActiveFocusItemChanged() {
                        const focus = studio.activeFocusItem
                        if (!focus || !scroll.visible || !content.Window.window) return
                        let ancestor = focus
                        while (ancestor && ancestor !== content) ancestor = ancestor.parent
                        if (ancestor !== content) return
                        const y = focus.mapToItem(scroll.contentItem, 0, 0).y
                        if (y < scroll.contentY) scroll.contentY = y
                        if (y + focus.height > scroll.contentY + scroll.height)
                            scroll.contentY = y + focus.height - scroll.height
                    }
                }
                Column {
                    id: content
                    x: pane.inset
                    y: K1.group
                    width: scroll.width - x - Math.max(x, scrollbar.visible ? scrollbar.width + K1.tight : 0)
                    spacing: K1.pad

                    Kit.Section {
                        visible: studio.current === 1
                        title: studio.t("图标浏览", "瀏覽圖示", "Icon browser")
                        contentItem: Column {
                            Kit.CheckRow {
                                id: labels
                                objectName: "labels"
                                text: studio.t("显示名称", "顯示名稱", "Show names")
                                checked: true
                                onPicked: next => checked = next
                            }
                            Kit.CheckRow {
                                id: density
                                objectName: "compact"
                                text: studio.t("紧凑排列", "緊密排列", "Compact grid")
                                onPicked: next => checked = next
                            }
                            Kit.FormRow {
                                id: orderRow
                                caption: studio.t("排列顺序", "排列順序", "Sort by")
                                Kit.Dropdown {
                                    id: order
                                    objectName: "order"
                                    Accessible.name: orderRow.caption
                                    x: orderRow.fieldX
                                    y: orderRow.fieldY
                                    width: orderRow.fieldWidth
                                    model: [studio.t("常用优先", "常用優先", "Frequently used first"),
                                            studio.t("名称", "名稱", "Name")]
                                }
                            }
                            Kit.FormRow {
                                id: searchRow
                                caption: studio.t("搜索内容", "搜尋內容", "Search for")
                                Kit.SearchField {
                                    x: searchRow.fieldX
                                    y: searchRow.fieldY
                                    width: searchRow.fieldWidth
                                    Accessible.name: searchRow.caption
                                    clearLabel: studio.clearText
                                    placeholderText: filter.placeholderText
                                    text: filter.text
                                    onTextEdited: filter.text = text
                                    onClearRequested: filter.clear()
                                }
                            }
                        }
                    }
                    Kit.Section {
                        visible: studio.current === 1
                        title: studio.t("预览", "預覽", "Preview")
                        contentItem: Column {
                            spacing: K1.inset
                            Kit.FormRow {
                                id: sizeRow
                                caption: studio.t("图标大小", "圖示大小", "Icon size")
                                enabled: grid.count > 0
                                Kit.Slider {
                                    id: iconScale
                                    objectName: "size"
                                    x: sizeRow.fieldX
                                    y: sizeRow.fieldY
                                    width: sizeRow.fieldWidth - sizeValue.width - K1.gap
                                    Accessible.name: sizeRow.caption
                                    from: 16
                                    to: 80
                                    stepSize: K1.tight
                                    snapMode: Kit.Slider.SnapAlways
                                    value: grid.iconSize
                                }
                                Label {
                                    id: sizeValue
                                    x: sizeRow.fieldX + sizeRow.fieldWidth - width
                                    anchors.verticalCenter: iconScale.verticalCenter
                                    width: K1.touch
                                    horizontalAlignment: Text.AlignRight
                                    font.family: Kit.Theme.font.mono
                                    font.pixelSize: K1.caption
                                    text: iconScale.value + " px"
                                }
                            }
                            Label {
                                visible: !grid.count
                                color: K1.muted
                                text: studio.t("没有匹配的图标", "沒有符合的圖示", "No matching icons")
                            }
                            Row {
                                spacing: K1.gap
                                Repeater {
                                    model: Math.max(0, Math.min(grid.count, 5, Math.floor(content.width / 104)))
                                    delegate: Column {
                                        required property int index
                                        width: 96
                                        spacing: K1.tight
                                        Kit.Icon {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            size: iconScale.value
                                            name: grid.model[parent.index] ?? ""
                                        }
                                        Label {
                                            visible: grid.labels
                                            width: parent.width
                                            text: grid.model[parent.index] ?? ""
                                            horizontalAlignment: Text.AlignHCenter
                                            font.pixelSize: K1.caption
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Column {
                        visible: studio.current === 2
                        width: parent.width
                        spacing: K1.pad
                        Kit.Field {
                            id: sample
                            width: parent.width
                            placeholderText: studio.t("输入一段文字", "輸入一段文字", "Enter sample text")
                            Accessible.name: placeholderText
                        }
                        Repeater {
                            model: [
                                [K1.sans, K1.heading, "Inter", "Aa   " + studio.t("文件与收藏", "檔案與收藏", "Files and favorites")],
                                [K1.sans, K1.body, "Noto Sans CJK", "简体中文    繁體中文    日本語    한국어"],
                                [K1.mono, K1.body, "JetBrains Mono", "01:02:03    1280 × 800    { 4, 8, 12, 16 }"],
                                [K1.serif, K1.heading, "Noto Serif · CJK", studio.t("十月，海风吹过草地。", "十月，海風吹過草地。", "An October breeze swept across the meadow.")],
                                [K1.sans, K1.heading, "Emoji · Symbols · Math", "🌿   🎨   🌐   ∫   ∞   √2   ⌘   ⇧"]
                            ]
                            delegate: Column {
                                required property var modelData
                                width: parent.width
                                spacing: K1.tight
                                Label { text: parent.modelData[2]; color: K1.muted; font.pixelSize: K1.caption }
                                Label {
                                    width: parent.width
                                    font.family: parent.modelData[0]
                                    font.pixelSize: parent.modelData[1]
                                    text: sample.text || parent.modelData[3]
                                    wrapMode: Text.Wrap
                                    elide: Text.ElideNone
                                }
                            }
                        }
                    }
                    Column {
                        visible: studio.current === 3
                        width: parent.width
                        Repeater {
                            model: [
                                ["tight", K1.tight, studio.t("名称与说明", "名稱與說明", "Name and description")],
                                ["gap", K1.gap, studio.t("图标与名称", "圖示與名稱", "Icon and label")],
                                ["inset", K1.inset, studio.t("工具区内边距", "工具區內距", "Toolbar padding")],
                                ["group", K1.group, studio.t("相邻选项组", "相鄰選項群組", "Related groups")],
                                ["pad", K1.pad, studio.t("内容区边距", "內容區邊距", "Page margin")],
                                ["section", K1.section, studio.t("独立分区", "獨立分區", "Sections")],
                                ["touch", K1.touch, studio.t("触控目标", "觸控目標", "Touch target")]
                            ]
                            delegate: Item {
                                required property var modelData
                                width: parent.width
                                height: Math.max(K1.touch, description.implicitHeight + K1.gap)
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.modelData[1]
                                    height: K1.inset
                                    color: K1.accent
                                }
                                Label {
                                    x: K1.touch + K1.group
                                    height: parent.height
                                    font.family: K1.mono
                                    font.pixelSize: K1.small
                                    text: parent.modelData[1] + " px"
                                }
                                Label {
                                    id: description
                                    x: 132
                                    width: Math.max(0, (token.visible ? token.x - K1.gap : parent.width) - x)
                                    height: parent.height
                                    wrapMode: Text.Wrap
                                    text: parent.modelData[2]
                                }
                                Label {
                                    id: token
                                    visible: parent.width > 400
                                    anchors.right: parent.right
                                    height: parent.height
                                    font.family: K1.mono
                                    font.pixelSize: K1.small
                                    text: parent.modelData[0]
                                    color: K1.muted
                                }
                                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
                            }
                        }
                    }
                    Kit.Section {
                        visible: studio.current === 4
                        title: studio.t("过渡", "轉場", "Transitions")
                        contentItem: Column {
                            Repeater {
                                model: [
                                    [studio.t("窗口", "視窗", "Window"), "window", K1.openMs, K1.closeMs],
                                    [studio.t("最小化与还原", "最小化與還原", "Minimize and restore"), "task", K1.minimizeMs, K1.restoreMs],
                                    [studio.t("顶部面板", "頂端面板", "Top panel"), "top", K1.slideInMs, K1.slideOutMs],
                                    [studio.t("底部菜单", "底部選單", "Bottom menu"), "bottom", K1.slideInMs, K1.slideOutMs]
                                ]
                                delegate: Kit.FormRow {
                                    id: row
                                    required property var modelData
                                    caption: modelData[0]
                                    Label {
                                        visible: width > implicitWidth
                                        x: row.fieldX
                                        y: row.fieldY
                                        width: play.x - x - K1.gap
                                        height: play.height
                                        horizontalAlignment: Text.AlignRight
                                        color: K1.muted
                                        font.family: K1.mono
                                        font.pixelSize: K1.caption
                                        text: row.modelData[2] + " / " + row.modelData[3] + " ms"
                                    }
                                    Kit.ActionButton {
                                        id: play
                                        objectName: row.modelData[1]
                                        x: row.fieldX + row.fieldWidth - width
                                        y: row.fieldY
                                        text: studio.t("预览", "預覽", "Preview")
                                        onClicked: {
                                            if (row.modelData[1] === "window")
                                                studio.openIcon("window", mapToItem(null, 0, 0, width, height))
                                            else if (row.modelData[1] === "task") studio.restore()
                                            else studio.slide(row.modelData[1])
                                        }
                                    }
                                }
                            }
                            Kit.CheckRow {
                                objectName: "reduced"
                                checked: Kit.Theme.reduceMotion
                                text: studio.t("减少动画", "減少動態效果", "Reduce motion")
                                onPicked: next => Kit.Theme.reduceMotion = next
                            }
                        }
                    }
                }
            }
            Kit.ActionBar {
                id: footer
                page: pane
                visible: studio.current <= 1 || studio.current === 4
                height: visible ? Math.max(implicitHeight, buttons.height + 2 * gap) : 0
                Label {
                    x: footer.margin
                    height: parent.height
                    width: Math.max(0, buttons.x - K1.gap - x)
                    text: studio.current ? "" : grid.currentName
                    font.family: K1.mono
                    font.pixelSize: K1.caption
                    color: K1.muted
                }
                Kit.ActionButton {
                    id: task
                    objectName: "restore"
                    visible: studio.current === 4
                    x: footer.margin
                    anchors.verticalCenter: parent.verticalCenter
                    text: studio.t("还原窗口", "還原視窗", "Restore window")
                    onClicked: studio.restore()
                }
                Kit.ActionRow {
                    id: buttons
                    visible: studio.current <= 1
                    anchors { right: parent.right; rightMargin: footer.margin; verticalCenter: parent.verticalCenter }
                    availableWidth: footer.available
                    Kit.ActionButton {
                        objectName: "preview"
                        visible: studio.current === 0
                        enabled: !!grid.currentName
                        text: studio.t("预览", "預覽", "Preview")
                        onClicked: grid.previewCurrent()
                    }
                    Kit.ActionButton {
                        objectName: "copy"
                        primary: true
                        enabled: studio.current === 1 || !!grid.currentName
                        text: studio.current ? studio.t("查看图标", "檢視圖示", "View icons")
                            : copied.running ? studio.t("已复制", "已複製", "Copied")
                            : studio.t("复制名称", "複製名稱", "Copy name")
                        onClicked: {
                            if (studio.current === 1) studio.navigate(0)
                            else studio.copyName(grid.currentName)
                        }
                    }
                }
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        visible: studio.modal
        onPressed: studio.dismiss()
    }
    Kit.WindowZoom {
        id: preview
        objectName: "windowZoom"
        opened: false
        anchors.centerIn: parent
        sourceComponent: Kit.DialogFrame {
            width: Math.min(424, studio.width - K1.section)
            height: 240
            workHeight: studio.height - (preview.minimized ? footer.height : 0)
            text: studio.previewName === "window" ? studio.t("窗口", "視窗", "Window") : studio.previewName
            minimizeLabel: preview.minimized ? studio.t("最小化", "最小化", "Minimize") : ""
            onMinimize: {
                studio.taskOffset = offset
                studio.dismiss()
            }
            closeLabel: studio.closeText
            onDismiss: studio.dismiss()
            Rectangle {
                anchors { fill: parent; margins: K1.frameEdge; topMargin: K1.frameHeight }
                color: K1.paper
                Row {
                    anchors.centerIn: parent
                    spacing: parent.width >= 320 ? K1.pad : K1.inset
                    Repeater {
                        model: [16, 24, 48, 96]
                        delegate: Item {
                            required property int modelData
                            width: Math.max(32, modelData)
                            height: 128
                            Kit.Icon {
                                anchors { horizontalCenter: parent.horizontalCenter; bottom: sizeText.top; bottomMargin: K1.inset }
                                name: studio.previewName
                                size: parent.modelData
                            }
                            Label {
                                id: sizeText
                                anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                                font.family: K1.mono
                                font.pixelSize: K1.caption
                                color: K1.muted
                                text: parent.modelData
                            }
                        }
                    }
                }
            }
        }
    }
    FocusScope {
        id: panels
        anchors.fill: parent
        visible: upper.progress > 0 || lower.progress > 0 || !!studio.panel
        enabled: !!studio.panel
        Kit.EdgeSlide { id: upper; opened: studio.panel === "top" }
        Kit.EdgeSlide { id: lower; opened: studio.panel === "bottom" }
        function selectIcon(name) {
            studio.dismiss()
            filter.clear()
            studio.current = 0
            grid.currentIndex = grid.names.indexOf(name)
            grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)
            grid.forceActiveFocus()
        }

        Rectangle {
            width: parent.width
            height: 112
            y: -height * (1 - upper.progress)
            enabled: studio.panel === "top"
            color: K1.dialog
            Kit.PaneStrip {
                id: galleryStrip
                anchors { fill: parent; topMargin: K1.gap; bottomMargin: K1.gap }
                minimumPaneWidth: 80
                model: ["pad", "tasks", "clip", "folder"]
                Accessible.name: studio.t("顶部面板", "頂端面板", "Top panel")
                onPicked: key => current = key
                delegate: Kit.PaneCell {
                    id: cell
                    strip: galleryStrip
                    sourceComponent: AbstractButton {
                        id: choice
                        focusPolicy: Qt.StrongFocus
                        hoverEnabled: true
                        Accessible.name: cell.modelData
                        background: Kit.Selection { selected: choice.visualFocus; hovered: choice.hovered; pressed: choice.down }
                        contentItem: Column {
                            spacing: K1.tight
                            topPadding: K1.inset
                            Kit.Icon { anchors.horizontalCenter: parent.horizontalCenter; name: cell.modelData; size: K1.touch }
                            Label {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: cell.modelData
                                font.pixelSize: K1.small
                            }
                        }
                        onClicked: panels.selectIcon(cell.modelData)
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: K1.link }
        }

        Rectangle {
            id: launcher
            width: Math.min(K1.menuWidth, parent.width)
            height: K1.menuRow * 3 + K1.gap * 2
            y: parent.height - height * lower.progress
            enabled: studio.panel === "bottom"
            color: K1.titleEdge
            Row {
                anchors.fill: parent
                anchors.margins: K1.tight
                Repeater {
                    model: [["files", "network", "theme"], ["home", "star", "documents"]]
                    delegate: Rectangle {
                        id: list
                        required property int index
                        required property var modelData
                        width: (launcher.width - K1.gap) / 2
                        height: parent.height
                        color: index ? K1.sidePanel : K1.paper
                        Kit.MenuColumn {
                            id: column
                            anchors.fill: parent
                            anchors.margins: K1.tight
                            contentHeight: items.height
                            Column {
                                id: items
                                width: column.usableWidth
                                Repeater {
                                    model: list.modelData
                                    delegate: Kit.MenuEntry {
                                        required property string modelData
                                        width: column.usableWidth
                                        height: column.rowHeight
                                        text: modelData
                                        accented: !!list.index
                                        primary: accented
                                        artwork: Kit.Icons.source(modelData, iconWidth)
                                        onClicked: panels.selectIcon(modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
