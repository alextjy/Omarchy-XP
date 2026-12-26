pragma ComponentBehavior: Bound
import QtQuick
import "../../k1/qml/Tokens.js" as K1

Rectangle {
    id: card
    required property var spec
    required property var options
    required property string language
    required property string appearance
    property var labels: ({})
    property var strings: null
    property var reading: ({})
    property var sources: ({})
    property var payload: ({})
    property var player: null
    property date now: new Date()
    property string fontFamily: K1.sans
    readonly property string monoFamily: K1.mono
    readonly property string readingFamily: K1.serif
    property bool preview: false
    property bool active: true
    property real scaleFactor: 1
    signal save(var changes)
    signal action(string name)
    readonly property bool classic: appearance === "classic"
    readonly property bool minimal: appearance === "minimal"
    readonly property color ink: minimal ? K1.paper : K1.text
    readonly property color accent: minimal ? K1.bright : K1.link
    readonly property string title: t("name", spec.name ?? t(spec.template))
    readonly property var locale: Qt.locale(language.replace("-", "_"))
    readonly property bool loaded: body.status === Loader.Ready || (!!spec.isolated && snapshot.status === Image.Ready)
    readonly property string entry: {
        switch (spec.template) {
        case "analog-clock":
        case "digital-clock": return "Clock.qml"
        case "metrics": return "Metrics.qml"
        case "calendar": return "Calendar.qml"
        case "music": return "Music.qml"
        case "note": return "Note.qml"
        case "countdown": return "Countdown.qml"
        case "weather": return "Weather.qml"
        default: return spec.source ?? ""
        }
    }

    function t(key, fallback = "") {
        const custom = spec.translations
        const translated = custom?.[language]?.[key] ?? custom?.en?.[key]
        if (translated) return translated
        const label = key.startsWith("resource.") ? key : "widget." + key
        return strings ? strings.t(label, fallback || key) : labels[label] ?? (fallback || key)
    }

    function dp(units) { return Math.round(units * scaleFactor) }

    radius: dp(classic ? 7 : 9)
    color: minimal ? "transparent" : classic ? K1.paper : Qt.alpha(K1.railStart, 0.85)
    border.width: minimal ? 0 : dp(classic ? 3 : 1)
    border.color: classic ? K1.titleBlue : Qt.alpha(K1.paper, 0.9)

    Rectangle {
        visible: card.classic && !card.spec.isolated
        x: 1
        y: 1
        width: parent.width - 2
        height: card.dp(25)
        radius: card.dp(6)
        gradient: Gradient {
            GradientStop { position: 0; color: K1.titleGlint }
            GradientStop { position: .22; color: K1.titleLight }
            GradientStop { position: .75; color: K1.titleBlue }
            GradientStop { position: 1; color: K1.titleEdge }
        }
        Rectangle {
            width: parent.width
            height: card.dp(4)
            anchors.bottom: parent.bottom
            color: K1.titleEdge
        }
        Text {
            anchors.fill: parent
            anchors.leftMargin: card.dp(K1.inset)
            anchors.rightMargin: card.dp(K1.gap)
            text: card.title
            textFormat: Text.PlainText
            font.family: card.fontFamily
            font.bold: true
            font.pixelSize: card.dp(K1.small)
            color: K1.paper
            style: Text.Raised
            styleColor: K1.shadow
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }

    Item {
        anchors.fill: parent
        anchors.margins: card.spec.isolated ? 0 : card.dp(K1.gap)
        anchors.topMargin: card.spec.isolated ? 0 : card.dp(card.classic ? K1.section : K1.gap)
        clip: true
        Loader {
            id: body
            anchors.fill: parent
            function load() {
                if (!card.spec.isolated && card.entry)
                    setSource(Qt.resolvedUrl(card.entry), {api: card})
                else source = ""
            }
            Component.onCompleted: load()
            Connections {
                target: card
                function onEntryChanged() { body.load() }
            }
        }
        Image {
            id: snapshot
            anchors.fill: parent
            source: card.spec.isolated ? card.payload.image ?? "" : ""
            cache: false
            fillMode: Image.PreserveAspectFit
        }
        WidgetText {
            anchors.fill: parent
            api: card
            visible: body.status === Loader.Error || (!!card.spec.isolated && !snapshot.source.toString())
            text: card.t(card.payload.error || body.status === Loader.Error ? "error" : "loading")
            wrapMode: Text.Wrap
        }
    }
}
