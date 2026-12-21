pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons

Flickable {
    id: scroll
    required property Column form
    readonly property real formWidth: width - (scrollbar.visible ? scrollbar.width + Style.space(6) : Style.space(12))
    contentHeight: form.height
    clip: true
    Accessible.role: Accessible.PropertyPage
    Accessible.onScrollUpAction: scrollBy(-height)
    Accessible.onScrollDownAction: scrollBy(height)

    function scrollBy(delta) {
        if (!visible || !enabled) return
        contentY = Math.max(0, Math.min(contentHeight - height, contentY + delta))
    }

    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: LunaScrollBar {
        id: scrollbar
        Accessible.name: scroll.Accessible.name
    }

    function reset() {
        contentY = 0
        highlight.target = null
    }

    function keepInView(item) {
        const y = item.mapToItem(form, 0, 0).y
        const limit = Math.max(0, contentHeight - height)
        if (y < contentY) contentY = Math.max(0, y)
        else if (y + item.height > contentY + height)
            contentY = Math.min(limit, y + item.height - height)
    }

    function findLabel(label) {
        function find(item) {
            if (!item.visible) return null
            if (item.text === label || item.title === label) return item
            for (const child of item.children) {
                const result = find(child)
                if (result) return result
            }
            return null
        }
        return find(form)
    }

    function reveal(target) {
        highlight.target = target
        if (target) matchFade.restart()
        else contentY = 0
    }

    // Newly loaded editors can change a section's height during layout.
    // Keep the outline attached to the actual control as it moves.
    Rectangle {
        id: highlight
        property Item target
        parent: target ?? scroll.contentItem
        anchors.fill: parent
        anchors.margins: -1
        z: 1
        visible: !!target && matchFade.running
        border.color: "#e69719"
        color: "#18ffcf54"
        radius: 3
        function reveal() {
            if (!target) return
            const y = target.mapToItem(scroll.form, 0, 0).y - Style.space(38)
            scroll.contentY = Math.max(0, Math.min(scroll.contentHeight - scroll.height, y))
        }
        Connections {
            target: scroll.form
            enabled: highlight.visible
            function onPositioningComplete() { highlight.reveal() }
        }
        SequentialAnimation on opacity {
            id: matchFade
            running: false
            onStarted: highlight.reveal()
            onFinished: highlight.target = null
            PropertyAction { value: 1 }
            PauseAnimation { duration: 1150 }
            NumberAnimation { to: 0; duration: 350 }
        }
    }
}
