pragma ComponentBehavior: Bound
import QtQuick
import "Tokens.js" as K1

// Labels wrap independently of their controls. A narrow field uses the
// whole line below its label, including when the text grows with scaling.
Item {
    id: row
    property QtObject metrics: Theme
    required property string caption
    property bool available: enabled
    property int preferredWidth: Math.round(width * 0.52)
    readonly property int inset: row.metrics.space(K1.tight)
    readonly property bool stacked: width < row.metrics.space(344)
    readonly property int fieldWidth: stacked ? width - 2 * inset : Math.min(preferredWidth, Math.floor(width * 0.57))
    readonly property int fieldX: width - fieldWidth - inset
    readonly property int fieldY: stacked ? label.implicitHeight + row.metrics.space(K1.gap)
                                          : Math.round((height - row.metrics.space(K1.buttonHeight)) / 2)
    width: parent.width
    implicitHeight: stacked ? label.implicitHeight + row.metrics.space(K1.buttonHeight + K1.group)
                            : Math.max(row.metrics.space(K1.row), label.implicitHeight + row.metrics.space(K1.inset))

    Text {
        id: label
        Accessible.ignored: true
        x: row.inset
        y: row.stacked ? row.metrics.space(K1.tight) : Math.round((parent.height - height) / 2)
        width: row.stacked ? row.fieldWidth : row.fieldX - x - row.metrics.space(K1.gap)
        textFormat: Text.PlainText
        font.family: row.metrics.font.family
        font.pixelSize: row.metrics.font.body
        color: row.available ? K1.text : K1.disabled
        text: row.caption
        wrapMode: Text.Wrap
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: K1.rule
    }
}
