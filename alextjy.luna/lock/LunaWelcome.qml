pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import qs.Commons as Commons
import "../../k1/qml/Tokens.js" as K1

Rectangle {
    id: page
    color: K1.lockSky
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true
    readonly property Luna skin: parent as Luna
    readonly property var lock: skin.view
    readonly property bool stacked: width < 704 && height >= width * 0.85
    readonly property real unit: Math.min(width / (stacked ? 360 : 704), height / 480, Math.max(1, height / 720))
    readonly property int middle: Math.round(width / 2)
    readonly property int centerY: Math.round((header.height + footer.y) / 2)
    readonly property rect box: Qt.rect(account.x + accountName.x, account.y + prompt.y + prompt.height + px(K1.tight),
                                        px(160), px(28))
    readonly property var locale: Qt.locale(Commons.I18n.formatLocale)
    property string tip: ""

    function px(value) {
        return Math.round(value * unit)
    }

    function showTip(key) {
        tip = tip === key ? "" : key
        tipTimeout.restart()
        lock.wakeRequested()
        lock.restorePasswordFocus()
    }

    readonly property LunaFonts fonts: LunaFonts {}
    LunaTranslations { id: strings; directory: Qt.resolvedUrl("i18n") }
    Timer { id: tipTimeout; interval: 6000; onTriggered: page.tip = "" }
    Timer {
        id: clock
        property date now: new Date()
        readonly property bool active: page.lock.inputEnabled || page.lock.loadBackground
        function refresh() {
            now = new Date()
            // Align to wall minutes even when the local hour repeats.
            interval = 60000 - now.getTime() % 60000
            if (active) restart()
        }
        onActiveChanged: active ? refresh() : stop()
        onTriggered: refresh()
    }
    Connections {
        target: page.lock
        function onWakeRequested() {
            if (Math.floor(Date.now() / 60000) !== Math.floor(clock.now.getTime() / 60000)) clock.refresh()
        }
        function onAuthenticatingPasswordChanged() { page.tip = "" }
        function onInputEnabledChanged() { page.tip = "" }
        function onFailureMessageChanged() { page.tip = "" }
        function onPasswordTextChanged() { page.tip = "" }
    }

    component Label: Text {
        textFormat: Text.PlainText
        color: K1.paper
        font.family: page.fonts.family
        font.pixelSize: page.px(K1.lead)
        verticalAlignment: Text.AlignVCenter
    }

    component IconButton: MouseArea {
        id: button
        required property string icon
        required property string label
        width: page.px(K1.buttonHeight)
        height: page.px(K1.buttonHeight)
        enabled: page.lock.inputEnabled && !page.lock.authenticatingPassword
        hoverEnabled: true
        opacity: page.lock.authenticatingPassword ? 0.55 : 1
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.onPressAction: if (visible && enabled) clicked(null)

        Image {
            x: Math.round((button.height - width) / 2) + (button.containsPress ? page.px(1) : 0)
            y: x
            width: page.px(K1.pad)
            height: width
            mipmap: true
            source: "art/" + button.icon + ".png"
            Rectangle {
                anchors.fill: parent
                anchors.margins: page.px(2)
                radius: button.icon === "power" ? page.px(K1.tight) : width / 2
                color: button.pressed ? Qt.alpha(K1.black, 0.19) : Qt.alpha(K1.paper, 0.21)
                visible: button.containsMouse
            }
        }
    }

    Image {
        y: header.height
        width: page.px(219)
        height: page.px(207)
        source: "art/shine.png"
    }

    Rectangle {
        id: header
        width: parent.width
        height: page.px(80)
        color: K1.lockBlue

        Label {
            width: parent.width
            y: page.px(K1.tight)
            height: page.px(40)
            text: clock.now.toLocaleTimeString(page.locale, Locale.ShortFormat)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: page.px(K1.display)
        }
        Label {
            x: page.px(K1.inset)
            width: parent.width - 2 * x
            y: page.px(K1.touch)
            height: page.px(K1.pad)
            text: clock.now.toLocaleDateString(page.locale, Locale.LongFormat)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: page.px(K1.body)
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: page.px(K1.fine)
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: page.px(2)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: K1.lockLine }
                GradientStop { position: 0.333; color: K1.paper }
                GradientStop { position: 0.8; color: K1.lockSky }
                GradientStop { position: 1; color: K1.lockLine }
            }
        }
    }

    Rectangle {
        visible: !page.stacked
        x: page.middle - page.px(2)
        y: header.height
        width: Math.max(1, page.px(1))
        height: footer.y - y
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha(K1.paper, 0.0) }
            GradientStop { position: 0.5; color: Qt.alpha(K1.paper, 0.51) }
            GradientStop { position: 1; color: Qt.alpha(K1.paper, 0.0) }
        }
    }

    Item {
        x: page.middle - (page.stacked ? width / 2 : width + page.px(K1.section))
        y: page.centerY - page.px(page.stacked ? 124 : 48)
        width: wordmark.implicitWidth
        height: page.px(96)

        Image {
            anchors.horizontalCenter: wordmark.horizontalCenter
            width: page.px(K1.item)
            height: width
            source: "art/omarchy.png"
            mipmap: true
        }
        Label {
            id: wordmark
            anchors.bottom: parent.bottom
            text: "Omarchy"
            font.bold: true
            font.pixelSize: page.px(K1.figure)
            font.letterSpacing: -1.35 * page.unit
        }
    }

    Rectangle {
        id: account
        x: page.stacked ? page.middle - page.px(160) : page.middle + page.px(K1.pad)
        y: page.centerY - (page.stacked ? page.px(K1.gap) : height / 2)
        width: page.px(320)
        height: page.px(96)
        radius: page.px(9)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: K1.lockMist }
            GradientStop { position: 1; color: page.color }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: Math.max(1, page.px(1))
            radius: parent.radius - 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: K1.lockBlue }
                GradientStop { position: 0.25; color: K1.lockBlue }
                GradientStop { position: 1; color: page.color }
            }
        }
        MouseArea {
            anchors.fill: parent
            enabled: page.skin.entry.enabled
            cursorShape: Qt.PointingHandCursor
            Accessible.role: Accessible.Button
            Accessible.name: accountName.text
            Accessible.onPressAction: if (visible && enabled) clicked(null)
            onClicked: {
                page.tip = ""
                page.lock.wakeRequested()
                page.lock.restorePasswordFocus()
            }
        }
        Rectangle {
            id: profile
            x: page.px(K1.inset)
            anchors.verticalCenter: parent.verticalCenter
            width: page.px(56)
            height: width
            radius: page.px(5)
            color: K1.paper
            border.color: K1.hot
            border.width: Math.max(1, page.px(2))
            Avatar {
                anchors.fill: parent
                anchors.margins: parent.border.width
            }
        }
        Label {
            id: accountName
            x: profile.x + profile.width + page.px(K1.inset)
            y: page.px(K1.gap)
            width: parent.width - x - page.px(K1.inset)
            height: page.px(K1.pad)
            text: Quickshell.env("USER") || Quickshell.env("LOGNAME") || "Omarchy"
            elide: Text.ElideRight
        }
        Label {
            id: prompt
            x: accountName.x
            y: accountName.y + accountName.height + page.px(K1.tight)
            width: accountName.width
            height: page.px(K1.group)
            text: page.lock.authenticatingPassword ? Commons.I18n.t("lock.checking") : strings.t("password")
            font.pixelSize: page.px(K1.caption)
            elide: Text.ElideRight
        }
        IconButton {
            id: unlock
            x: accountName.x + page.box.width + page.px(K1.gap)
            y: page.box.y - account.y + Math.round((page.box.height - height) / 2)
            icon: "submit"
            label: strings.t("unlock")
            onClicked: page.skin.submit()
        }
        IconButton {
            id: help
            x: unlock.x + unlock.width
            y: unlock.y
            icon: "help"
            label: strings.t("help")
            onClicked: page.showTip("hint")
        }
    }

    // The shell draws its own masked input above this drop shadow.
    Rectangle {
        x: page.box.x + page.px(2)
        y: page.box.y + page.px(2)
        width: page.box.width
        height: page.box.height
        radius: page.px(3)
        color: Qt.alpha(K1.lockBlue, 0.5)
    }

    Rectangle {
        id: footer
        anchors.bottom: parent.bottom
        width: page.width
        height: page.px(72)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: K1.lockHorizon }
            GradientStop { position: 1; color: K1.lockBlue }
        }
        Rectangle {
            width: parent.width
            height: page.px(2)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: K1.lockRim }
                GradientStop { position: 0.4; color: K1.lockAccent }
                GradientStop { position: 0.915; color: K1.lockBlue }
                GradientStop { position: 1; color: K1.lockRim }
            }
        }
        IconButton {
            id: power
            x: page.px(K1.pad - K1.tight)
            anchors.verticalCenter: parent.verticalCenter
            width: powerText.x + powerText.implicitWidth
            icon: "power"
            label: strings.t("power")
            onClicked: page.showTip("powerHint")
            Label {
                id: powerText
                x: power.height + page.px(K1.tight)
                height: parent.height
                text: power.label
                font.underline: power.containsMouse
            }
        }
        Label {
            visible: page.skin.entry.length > 0 && implicitWidth <= width
            x: power.x + power.width + page.px(K1.group)
            width: parent.width - x - page.px(K1.pad)
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: strings.t("clear")
            font.pixelSize: page.px(K1.small)
        }
    }

    Rectangle {
        id: balloon
        readonly property bool powerTip: page.tip === "powerHint"
        readonly property int tailHeight: page.px(16)
        readonly property int targetX: powerTip ? power.x + power.height / 2
            : page.tip === "hint" ? account.x + help.x + help.width / 2 : page.box.x + page.px(14)
        readonly property int below: page.box.y + page.box.height + tailHeight + page.px(4)
        readonly property bool above: powerTip || below + height > footer.y + page.px(12)
        visible: message.text.length > 0
        width: Math.min(page.px(268), page.width - 2 * page.px(K1.gap))
        height: message.implicitHeight + 2 * message.y
        x: powerTip ? power.x : Math.min(page.box.x, page.width - width - page.px(8))
        y: powerTip ? footer.y + power.y - height - tailHeight - page.px(4)
            : above ? account.y - height - tailHeight : below
        radius: page.px(6)
        color: K1.tooltip
        border.color: K1.text
        BalloonTail {
            id: pointer
            width: page.px(21)
            height: balloon.tailHeight
            readonly property bool towardLeft: balloon.targetX < balloon.x + balloon.width / 2
            x: Math.max(page.px(8), Math.min(balloon.width - width - page.px(8),
                balloon.targetX - balloon.x - (towardLeft ? 0 : width)))
            y: balloon.above ? balloon.height - 1 : 1 - height
            outline: balloon.border.color
            transform: Scale {
                origin.x: page.px(21) / 2
                origin.y: balloon.tailHeight / 2
                xScale: pointer.towardLeft ? -1 : 1
                yScale: balloon.above ? 1 : -1
            }
        }
        Label {
            id: message
            x: page.px(K1.inset)
            y: page.px(K1.gap)
            width: parent.width - 2 * x
            font.pixelSize: page.px(K1.caption)
            color: K1.text
            wrapMode: Text.Wrap
            text: page.tip ? strings.t(page.tip) : page.lock.failureMessage
                || (page.lock.fingerprintUnavailable ? Commons.I18n.t("lock.fingerprintUnavailable") : "")
        }
    }
}
