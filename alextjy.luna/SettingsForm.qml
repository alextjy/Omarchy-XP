pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Flickable {
    id: scroll
    required property Column form
    required property int rightInset
    readonly property real formWidth: Math.max(1, width - Math.max(rightInset, scrollbar.width + Style.space(2)))
    contentHeight: form.height + Style.space(K1.pad)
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
        lineHeight: Style.space(K1.row)
        Accessible.name: scroll.Accessible.name
    }

    function reset() {
        cancelFlick()
        contentY = 0
        matchFade.stop()
        highlight.target = null
    }

    function keepInView(item) {
        const y = item.mapToItem(form, 0, 0).y
        const limit = Math.max(0, contentHeight - height)
        if (item.height > height || y < contentY) contentY = Math.max(0, Math.min(limit, y))
        else if (y + item.height > contentY + height)
            contentY = Math.min(limit, y + item.height - height)
    }

    function findLabel(label) {
        function find(item) {
            if (!item.visible) return null
            if (item.text === label || item.title === label || item.caption === label
                    || (item.activeFocusOnTab && item.Accessible.name === label)) return item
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
        border.color: K1.accent
        color: Qt.alpha(K1.mark, 0.24)
        Rectangle { width: Style.space(K1.stripe); height: parent.height; color: K1.accent }
        function reveal() {
            if (!target) return
            const y = target.mapToItem(scroll.form, 0, 0).y - Style.space(K1.navHeight)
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
            NumberAnimation { to: 0; duration: Style.reduceMotion ? 0 : Style.duration(K1.localMs) }
        }
    }
}
