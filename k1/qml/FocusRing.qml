import QtQuick
import "Tokens.js" as K1

// One-pixel keyboard cue. Paint inside the last pixel on each edge.
Canvas {
    property color ink: K1.black
    onInkChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        if (width < 2 || height < 2) return
        ctx.strokeStyle = ink
        ctx.setLineDash([1, 1])
        ctx.strokeRect(0.5, 0.5, width - 1, height - 1)
    }
}
