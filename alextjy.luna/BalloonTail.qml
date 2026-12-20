import QtQuick

Canvas {
    property color fill: "#ffffe1"
    property color outline: "#716f64"
    onVisibleChanged: if (visible) requestPaint()
    onFillChanged: requestPaint()
    onOutlineChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.fillStyle = fill
        ctx.strokeStyle = outline
        ctx.lineJoin = "round"
        ctx.beginPath()
        ctx.moveTo(0.5, 0)
        ctx.lineTo(width - 1, height - 1)
        ctx.lineTo(width * 0.7, 0)
        ctx.fill()
        ctx.stroke()
    }
}
