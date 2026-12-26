pragma Singleton
import QtQuick
import "Tokens.js" as K1

// Stand-alone defaults. Hosts can supply the same properties via a component's metrics.
QtObject {
    id: theme
    property real scale: 1
    property bool reduceMotion: false
    readonly property FontLoader sans: FontLoader { source: "../fonts/inter.ttf" }
    readonly property FontLoader mono: FontLoader { source: "../fonts/jetbrains_mono.ttf" }
    readonly property FontLoader serif: FontLoader { source: "../fonts/noto_serif.ttf" }
    readonly property QtObject font: QtObject {
        readonly property string family: theme.sans.name || K1.sans
        readonly property string mono: theme.mono.name || K1.mono
        readonly property string serif: theme.serif.name || K1.serif
        readonly property int body: theme.space(K1.body)
        readonly property int caption: theme.space(K1.caption)
        readonly property int title: theme.space(K1.title)
        readonly property int heading: theme.space(K1.heading)
    }

    function space(value) { return Math.round(value * scale) }
    function duration(ms) { return reduceMotion ? 0 : ms }
}
