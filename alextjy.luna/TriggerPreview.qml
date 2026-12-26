pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Services.UPower
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Item {
    id: sample
    required property Flickable viewport
    required property string trigger
    property int fingers: 2
    property string modifiers: ""
    property string keyLabel: ""
    property int holdTime: 0
    property bool small: false
    property bool highlighted: false
    property bool compactKeys: false
    readonly property bool holding: trigger === "holdRelease"
    readonly property bool moving: fingers > 0 || trigger.startsWith("wheel")
    readonly property bool canPlay: {
        if (!visible || !enabled || !Window.window?.visible || Style.reduceMotion || !viewport) return false
        let top = 0
        for (let item = sample; item && item !== viewport.contentItem; item = item.parent)
            top += item.y
        return top < viewport.contentY + viewport.height && top + height > viewport.contentY
    }
    implicitWidth: content.implicitWidth
    implicitHeight: Style.space(small ? 36 : 80)
    opacity: enabled ? 1 : 0.5

    // Restart only for a different input. Editing an app or output shortcut
    // must not replay the trigger on every keystroke.
    function play() {
        if (canPlay) demo.restart()
    }
    TapHandler { onTapped: sample.play() }
    onCanPlayChanged: {
        if (!canPlay) demo.stop()
        else if (!small || !UPower.onBattery) play()
    }
    onTriggerChanged: if (!small) play()
    onFingersChanged: if (!small) play()
    onModifiersChanged: play()
    onHighlightedChanged: if (highlighted) play()

    SequentialAnimation {
        id: demo
        property real modifierDepth: 0
        property real depth: 0
        property real progress: 0
        loops: sample.small || UPower.onBattery ? 1 : 2
        PropertyAction { target: demo; properties: "modifierDepth,depth,progress"; value: 0 }
        PauseAnimation { duration: 100 }
        NumberAnimation {
            target: demo; property: "modifierDepth"; to: 1
            duration: sample.modifiers ? K1.localMs : 0
            easing.type: Easing.OutQuad
        }
        PauseAnimation { duration: sample.modifiers ? 140 : 0 }
        NumberAnimation { target: demo; property: "depth"; to: 1; duration: K1.localMs; easing.type: Easing.OutQuad }
        NumberAnimation {
            target: demo; property: "progress"; to: 1
            duration: sample.holding ? sample.holdTime : sample.moving ? 700 : 0
            easing.type: sample.holding ? Easing.Linear : Easing.InOutCubic
        }
        PauseAnimation { duration: sample.moving ? 100 : 300 }
        NumberAnimation { target: demo; property: "depth"; to: 0; duration: K1.localMs }
        NumberAnimation { target: demo; property: "modifierDepth"; to: 0; duration: sample.modifiers ? K1.localMs : 0 }
        PropertyAction { target: demo; property: "progress"; value: 0 }
        PauseAnimation { duration: 260 }
    }

    Row {
        id: content
        anchors.centerIn: parent
        height: sample.height
        scale: Math.min(1, sample.width / Math.max(1, implicitWidth))
        Repeater {
            model: sample.modifiers ? sample.modifiers.split("+") : []
            delegate: Row {
                required property string modelData
                height: content.height
                KeyCap {
                    label: parent.modelData
                    depth: demo.running ? demo.modifierDepth : 0
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Style.space(sample.compactKeys ? 12 : 24)
                    horizontalAlignment: Text.AlignHCenter
                    text: "+"
                    font.family: Style.font.family
                    font.pixelSize: Style.font.title
                    color: K1.muted
                }
            }
        }
        KeyCap {
            visible: !!sample.keyLabel
            label: sample.keyLabel
            depth: demo.running ? demo.depth : Style.reduceMotion ? 1 : 0
        }
        Loader {
            active: !sample.keyLabel
            visible: active
            height: content.height
            sourceComponent: GestureDiagram {
                small: sample.small
                trigger: sample.trigger
                fingers: sample.fingers
                progress: demo.running ? demo.progress : 0
                pressure: demo.running ? demo.depth : 1
            }
        }
    }

    component KeyCap: Rectangle {
        id: cap
        required property string label
        required property real depth
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(Style.space(sample.compactKeys ? 28 : 44),
                        Math.ceil(legend.implicitWidth) + Style.space(sample.compactKeys ? 10 : 22))
        height: Style.space(sample.compactKeys ? 34 : 41)
        radius: Style.space(7)
        color: K1.field
        border.color: K1.muted
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: cap.radius - 1
            color: K1.line
        }
        Rectangle {
            x: Style.space(2)
            y: 1 + cap.depth * Style.space(4)
            width: parent.width - 2 * x
            height: parent.height - Style.space(7)
            radius: cap.radius - 2
            border.color: K1.field
            gradient: Gradient {
                GradientStop { position: 0; color: K1.paper }
                GradientStop { position: 1; color: K1.rule }
            }
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                opacity: cap.depth
                border.color: K1.link
                gradient: Gradient {
                    GradientStop { position: 0; color: K1.titleGlint }
                    GradientStop { position: 0.45; color: K1.titleLight }
                    GradientStop { position: 1; color: K1.link }
                }
            }
            Text {
                id: legend
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: cap.label
                font.family: Style.font.family
                font.pixelSize: sample.compactKeys ? Style.font.body : Style.font.title
                font.bold: true
                color: cap.depth > 0.75 ? K1.paper : K1.ink
            }
        }
    }
}
