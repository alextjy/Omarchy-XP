pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import "Tokens.js" as K1

T.ScrollBar {
    id: bar
    property QtObject metrics: Theme
    property int lineHeight: bar.metrics.space(K1.pad)
    implicitWidth: bar.metrics.space(17)
    visible: size < 1 && height > 0
    interactive: true
    padding: 0
    verticalPadding: Math.min(width, Math.floor(height / 3))
    horizontalPadding: 1
    minimumSize: Math.min(1, bar.metrics.space(K1.inset) / Math.max(1, availableHeight))
    stepSize: lineHeight * size / Math.max(1, height)
    Accessible.onPreviousPageAction: page(-1)
    Accessible.onNextPageAction: page(1)

    function page(direction) {
        if (visible && enabled && interactive)
            position = Math.max(0, Math.min(1 - size, position + direction * size))
    }

    component Arrow: Image {
        id: arrow
        required property bool up
        readonly property bool atEnd: up ? bar.position <= 0 : bar.position + bar.size >= 1 - 0.000001
        readonly property int frame: (up ? 0 : 4) + (atEnd ? 3 : hit.containsPress ? 2 : hit.containsMouse ? 1 : 0)
        onAtEndChanged: if (atEnd) repeatStep.stop()
        width: bar.width
        height: bar.verticalPadding
        y: up ? 0 : bar.height - height
        source: "../controls/scrollarrows.png"
        sourceClipRect: Qt.rect(0, frame * 17, 17, 17)
        smooth: false
        Image {
            anchors.centerIn: parent
            width: Math.min(bar.metrics.space(9), parent.height)
            height: width
            source: "../controls/scrollarrowglyphs.png"
            sourceClipRect: Qt.rect(0, arrow.frame * 9, 9, 9)
            smooth: false
        }
        MouseArea {
            id: hit
            anchors.fill: parent
            hoverEnabled: true
            onPressed: arrow.step()
            Timer {
                interval: 400
                running: hit.containsPress && !arrow.atEnd
                onTriggered: repeatStep.start()
            }
            Timer {
                id: repeatStep
                interval: 55
                repeat: true
                onTriggered: arrow.step()
            }
            onContainsPressChanged: if (!containsPress) repeatStep.stop()
        }
        function step() {
            if (atEnd) return
            if (up) bar.decrease()
            else bar.increase()
        }
    }

    background: Image {
        source: "../controls/scrollshaftvertical.png"
        sourceClipRect: Qt.rect(0, 0, 17, 17)
        smooth: false
    }
    Arrow { up: true }
    Arrow { up: false }
    // Leave the handle to Qt's drag logic. The shaft advances one page.
    MouseArea {
        width: bar.width
        y: bar.topPadding
        height: bar.availableHeight
        onPressed: event => {
            const y = event.y + bar.topPadding
            if (y < grip.y) bar.page(-1)
            else if (y > grip.y + grip.height) bar.page(1)
            else event.accepted = false
        }
    }
    contentItem: BorderImage {
        id: grip
        readonly property int frame: bar.pressed ? 2 : hover.hovered ? 1 : 0
        source: bar.pressed ? "../controls/scroll-down.png" : hover.hovered ? "../controls/scroll-hot.png" : "../controls/scroll-normal.png"
        border { left: 3; right: 3; top: 3; bottom: 3 }
        smooth: false
        HoverHandler { id: hover }
        Image {
            visible: grip.height >= bar.metrics.space(20)
            anchors.centerIn: parent
            width: bar.metrics.space(8)
            height: width
            source: "../controls/scrollthumbgrippervertical.png"
            sourceClipRect: Qt.rect(0, grip.frame * 8, 8, 8)
            smooth: false
        }
    }
}
