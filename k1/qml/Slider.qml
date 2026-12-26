import QtQuick
import QtQuick.Templates as T
import "Tokens.js" as K1

T.Slider {
    id: slider
    property QtObject metrics: Theme
    implicitWidth: metrics.space(K1.rail)
    implicitHeight: metrics.space(K1.buttonHeight)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    padding: 0
    handle: Item {
        width: face.thumbWidth
        height: slider.height
        x: slider.visualPosition * (slider.width - width)
    }
    background: SliderFace {
        id: face
        metrics: slider.metrics
        centerX: slider.handle.x + thumbWidth / 2
        down: slider.pressed
        hot: slider.hovered
        focused: slider.visualFocus
        FocusRing {
            anchors.fill: parent
            ink: K1.focus
            visible: slider.visualFocus
        }
    }
}
