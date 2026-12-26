import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "../../k1/qml/Tokens.js" as K1

// Only move the native field once the artwork is ready. Leaving this state
// restores the original bindings, including on an already visible screen.
Loader {
    id: skin
    required property var view
    required property BorderSurface field
    required property TextInput entry
    required property Text prompt
    required property Text fingerprint
    required property Text notice

    active: Commons.Color.shellValues["lock.layout"] === "alextjy.luna"
    source: "LunaWelcome.qml"

    // Loader drops its item before Qt finishes leaving the state.
    readonly property rect box: item?.box ?? Qt.rect(0, 0, 0, 0)
    readonly property real fieldOffset: box.x - (width - box.width) / 2

    function px(value) {
        return item?.px(value) ?? value
    }

    // Keep the native long-entry behaviour with the smaller XP field.
    FontMetrics {
        id: dots
        font.family: skin.item?.fonts.family ?? Style.font.family
        font.pixelSize: skin.px(K1.lead)
        font.letterSpacing: skin.px(1)
    }
    readonly property real dotScale: Math.min(1, Math.max(1, entry.width - 4)
        / Math.max(1, entry.length * dots.advanceWidth("●")))

    function submit() {
        if (entry.enabled) entry.accepted()
        view.restorePasswordFocus()
    }

    states: State {
        when: skin.status === Loader.Ready
        PropertyChanges {
            target: skin.field
            width: skin.box.width
            height: skin.box.height
            anchors.horizontalCenterOffset: skin.LayoutMirroring.enabled ? -skin.fieldOffset : skin.fieldOffset
            anchors.verticalCenterOffset: skin.box.y - (skin.height - skin.box.height) / 2
            radius: skin.px(3)
            borderSpec: Border.none()
            color: K1.paper
        }
        PropertyChanges {
            target: skin.entry
            anchors.leftMargin: skin.px(K1.gap)
            anchors.rightMargin: skin.px(skin.fingerprint.visible ? K1.pad + K1.tight : K1.gap)
            horizontalAlignment: TextInput.AlignLeft
            font.family: dots.font.family
            font.pixelSize: Math.max(1, Math.floor(dots.font.pixelSize * skin.dotScale))
            font.letterSpacing: dots.font.letterSpacing * skin.dotScale
            cursorVisible: skin.entry.activeFocus && skin.view.showPasswordCursor
        }
        PropertyChanges {
            target: skin.fingerprint
            anchors.rightMargin: skin.px(K1.tight)
            font.pixelSize: skin.px(K1.heading)
        }
        PropertyChanges { target: skin.prompt; visible: false }
        PropertyChanges { target: skin.notice; visible: false }
    }
}
