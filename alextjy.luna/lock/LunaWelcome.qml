pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import qs.Commons as Commons

Rectangle {
    id: page
    color: "#5a7edc"
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true
    readonly property Luna skin: parent as Luna
    readonly property var lock: skin.view
    readonly property bool stacked: width < 680 && height >= width * 0.85
    readonly property real unit: Math.min(width / (stacked ? 360 : 680), height / 480, Math.max(1, height / 720))
    readonly property int middle: Math.round(width / 2)
    readonly property int centerY: Math.round((header.height + footer.y) / 2)
    readonly property rect box: Qt.rect(account.x + px(78), account.y + px(51), px(161), px(27))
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
        color: "#ffffff"
        font.family: page.fonts.family
        font.pixelSize: page.px(19)
        verticalAlignment: Text.AlignVCenter
    }

    component IconButton: MouseArea {
        id: button
        required property string icon
        required property string label
        width: page.px(24)
        height: page.px(24)
        enabled: page.lock.inputEnabled && !page.lock.authenticatingPassword
        hoverEnabled: true
        opacity: page.lock.authenticatingPassword ? 0.55 : 1
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.onPressAction: if (visible && enabled) clicked(null)

        Rectangle {
            x: page.px(2)
            y: x
            width: parent.height
            height: width
            radius: page.px(3)
            color: "#002f93"
        }
        Image {
            x: parent.containsPress ? page.px(1) : 0
            y: x
            width: parent.height
            height: width
            source: "art/" + button.icon + ".png"
            Rectangle {
                anchors.fill: parent
                radius: page.px(3)
                color: button.pressed ? "#31000000" : "#35ffffff"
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
        color: "#00309c"

        Label {
            width: parent.width
            y: page.px(6)
            height: page.px(40)
            text: clock.now.toLocaleTimeString(page.locale, Locale.ShortFormat)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: page.px(34)
        }
        Label {
            x: page.px(12)
            width: parent.width - 2 * x
            y: page.px(47)
            height: page.px(22)
            text: clock.now.toLocaleDateString(page.locale, Locale.LongFormat)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: page.px(15)
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: page.px(11)
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: page.px(2)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#7592d8" }
                GradientStop { position: 0.333; color: "#f3f3f4" }
                GradientStop { position: 0.8; color: "#476ecd" }
                GradientStop { position: 1; color: "#92a9de" }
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
            GradientStop { position: 0; color: "#00ffffff" }
            GradientStop { position: 0.5; color: "#83ffffff" }
            GradientStop { position: 1; color: "#00ffffff" }
        }
    }

    Item {
        x: page.middle - (page.stacked ? width / 2 : width + page.px(33))
        y: page.centerY - page.px(page.stacked ? 124 : 48)
        width: wordmark.implicitWidth
        height: page.px(96)

        Image {
            anchors.horizontalCenter: wordmark.horizontalCenter
            width: page.px(65)
            height: width
            source: "art/omarchy.png"
            mipmap: true
        }
        Label {
            id: wordmark
            anchors.bottom: parent.bottom
            text: "Omarchy"
            font.bold: true
            font.pixelSize: page.px(30)
            font.letterSpacing: -1.35 * page.unit
        }
    }

    Rectangle {
        id: account
        x: page.stacked ? page.middle - page.px(160) : page.middle + page.px(20)
        y: page.centerY - page.px(page.stacked ? 8 : 46)
        width: page.px(320)
        height: page.px(92)
        radius: page.px(9)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#a5bbf6" }
            GradientStop { position: 1; color: page.color }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: Math.max(1, page.px(1))
            radius: parent.radius - 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#00309c" }
                GradientStop { position: 0.25; color: "#00309c" }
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
            x: page.px(11)
            anchors.verticalCenter: parent.verticalCenter
            width: page.px(56)
            height: width
            radius: page.px(5)
            color: "#ffffff"
            border.color: "#ffcc00"
            border.width: Math.max(1, page.px(2))
            Avatar {
                anchors.fill: parent
                anchors.margins: parent.border.width
            }
        }
        Label {
            id: accountName
            x: page.px(78)
            y: page.px(6)
            width: parent.width - x - page.px(12)
            height: page.px(26)
            text: Quickshell.env("USER") || Quickshell.env("LOGNAME") || "Omarchy"
            elide: Text.ElideRight
        }
        Label {
            x: page.px(78)
            y: page.px(32)
            width: parent.width - x - page.px(12)
            height: page.px(17)
            text: page.lock.authenticatingPassword ? Commons.I18n.t("lock.checking") : strings.t("password")
            font.pixelSize: page.px(12)
            elide: Text.ElideRight
        }
        IconButton {
            x: page.px(251)
            y: page.px(52)
            icon: "submit"
            label: strings.t("unlock")
            onClicked: page.skin.submit()
        }
        IconButton {
            id: help
            x: page.px(283)
            y: page.px(52)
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
        color: "#8000309c"
    }

    Rectangle {
        id: footer
        anchors.bottom: parent.bottom
        width: page.width
        height: page.px(72)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#3934ae" }
            GradientStop { position: 1; color: "#003096" }
        }
        Rectangle {
            width: parent.width
            height: page.px(2)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#444e7e" }
                GradientStop { position: 0.4; color: "#f89636" }
                GradientStop { position: 0.915; color: "#0f3a93" }
                GradientStop { position: 1; color: "#334785" }
            }
        }
        IconButton {
            id: power
            x: page.px(25)
            anchors.verticalCenter: parent.verticalCenter
            width: height + page.px(6) + powerText.implicitWidth
            icon: "power"
            label: strings.t("power")
            onClicked: page.showTip("powerHint")
            Label {
                id: powerText
                x: page.px(30)
                height: parent.height
                text: power.label
                font.underline: power.containsMouse
            }
        }
        Label {
            visible: page.skin.entry.length > 0 && implicitWidth <= width
            x: power.x + power.width + page.px(16)
            width: parent.width - x - page.px(25)
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: strings.t("clear")
            font.pixelSize: page.px(14)
        }
    }

    Rectangle {
        id: balloon
        readonly property bool powerTip: page.tip === "powerHint"
        readonly property int tailHeight: page.px(16)
        readonly property int targetX: powerTip ? power.x + page.px(12)
            : page.tip === "hint" ? account.x + help.x + help.width / 2 : page.box.x + page.px(14)
        readonly property int below: page.box.y + page.box.height + tailHeight + page.px(4)
        readonly property bool above: powerTip || below + height > footer.y + page.px(12)
        visible: message.text.length > 0
        width: Math.min(page.px(266), page.width - page.px(16))
        height: message.implicitHeight + page.px(18)
        x: powerTip ? power.x : Math.min(page.box.x, page.width - width - page.px(8))
        y: powerTip ? footer.y + power.y - height - tailHeight - page.px(4)
            : above ? account.y - height - tailHeight : below
        radius: page.px(6)
        color: "#ffffe1"
        border.color: "#000000"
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
            x: page.px(10)
            y: page.px(9)
            width: parent.width - 2 * x
            font.pixelSize: page.px(13)
            color: "#000000"
            wrapMode: Text.Wrap
            text: page.tip ? strings.t(page.tip) : page.lock.failureMessage
                || (page.lock.fingerprintUnavailable ? Commons.I18n.t("lock.fingerprintUnavailable") : "")
        }
    }
}
