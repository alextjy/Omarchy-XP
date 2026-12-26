import QtQuick
import "TouchOptions.js" as Touch
import "../k1/qml/Tokens.js" as K1

// Draw at the actual size of the control. The same paths serve the rule
// editor and the small two-finger examples in the window settings.
Canvas {
    required property string trigger
    required property int fingers
    required property real progress
    required property real pressure
    required property bool small
    readonly property real designWidth: fingers ? 144 : 98
    implicitWidth: Math.round(height * designWidth / 88)
    onTriggerChanged: requestPaint()
    onFingersChanged: requestPaint()
    onProgressChanged: requestPaint()
    onPressureChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.translate(width / 2, height / 2)
        ctx.scale(width / designWidth, height / 88)
        ctx.lineJoin = "round"
        ctx.lineCap = "round"
        if (fingers) drawPad(ctx)
        else drawMouse(ctx)
    }

    function box(ctx, x, y, w, h, radius, fill, outline) {
        ctx.beginPath()
        ctx.roundedRect(x, y, w, h, radius, radius)
        ctx.fillStyle = fill
        ctx.fill()
        if (outline) {
            ctx.strokeStyle = outline
            ctx.lineWidth = small ? 2.5 : 1.3
            ctx.stroke()
        }
    }

    function arrow(ctx, tip, length) {
        const head = small ? 10 : 7
        ctx.beginPath()
        ctx.moveTo(tip - length, 0)
        ctx.lineTo(tip, 0)
        ctx.moveTo(tip - head, -head)
        ctx.lineTo(tip, 0)
        ctx.lineTo(tip - head, head)
        ctx.lineWidth = small ? 6 : 3.6
        ctx.strokeStyle = K1.link
        ctx.stroke()
    }

    function finger(ctx, x, y) {
        const radius = (small ? 9 : fingers === 5 ? 5.5 : 6.5) * (1.12 - 0.12 * pressure)
        ctx.beginPath()
        ctx.arc(x, y, radius + 3, 0, 2 * Math.PI)
        ctx.fillStyle = Qt.alpha(K1.blue, 0.2)
        ctx.fill()
        ctx.beginPath()
        ctx.arc(x, y, radius, 0, 2 * Math.PI)
        const blue = ctx.createLinearGradient(0, y - radius, 0, y + radius)
        blue.addColorStop(0, K1.titleGlint)
        blue.addColorStop(1, K1.titleEdge)
        ctx.fillStyle = blue
        ctx.fill()
        ctx.strokeStyle = K1.link
        ctx.lineWidth = small ? 2.5 : 1.2
        ctx.stroke()
    }

    function drawPad(ctx) {
        const surface = ctx.createLinearGradient(0, -40, 0, 40)
        surface.addColorStop(0, K1.rule)
        surface.addColorStop(0.28, K1.railStart)
        surface.addColorStop(1, K1.mist)
        box(ctx, -70, -41, 140, 83, 12, K1.railBorder, K1.muted)
        box(ctx, -69, -41, 138, 80, 11, K1.paper)
        box(ctx, -66, -38, 132, 74, 9, surface, K1.railBorder)
        ctx.translate(0, -1)
        ctx.globalAlpha = 0.26 + 0.74 * pressure
        const direction = Touch.compass.indexOf(trigger)
        if (direction >= 0) {
            drawSwipe(ctx, direction)
        } else if (trigger === "holdRelease") {
            ctx.globalAlpha = pressure
            for (let i = 0; i < fingers; ++i) finger(ctx, (i - (fingers - 1) / 2) * 23, -4)
            box(ctx, -28, 16, 56, 4, 2, K1.railBorder)
            if (progress) box(ctx, -28, 16, 56 * progress, 4, 2, K1.link)
        } else {
            drawPinch(ctx)
        }
    }

    function drawSwipe(ctx, direction) {
        const diagonal = direction % 2 !== 0
        const horizontal = direction % 4 === 0
        const reach = horizontal ? 56 : diagonal ? 39 : 31
        const start = horizontal ? -32 : diagonal && fingers >= 4 ? -10 : -17
        const x = start + (8 - start) * progress
        const tip = reach * (0.76 + 0.24 * progress)
        ctx.rotate(direction * Math.PI / 4)
        arrow(ctx, tip, tip - x - 11)
        const spacing = small ? 25 : fingers === 5 ? 13 : 17
        for (let i = 0; i < fingers; ++i) {
            const y = (i - (fingers - 1) / 2) * spacing
            if (x > start) box(ctx, start, y - 3, x - start, 6, 3, Qt.alpha(K1.accent, 0.26))
            finger(ctx, x, y)
        }
    }

    function drawPinch(ctx) {
        const turn = trigger === "rotateLeft" || trigger === "rotateRight"
        const inward = trigger === "contract"
        const spread = inward ? 1 - progress : progress
        const radius = turn ? 20 : 14 + spread * (fingers === 2 ? 23 : 12)
        const sign = trigger === "rotateLeft" ? -1 : 1
        if (turn) {
            ctx.scale(sign, 1)
            ctx.beginPath()
            ctx.arc(0, 0, 33, -2.55, -0.45)
            ctx.lineWidth = 3
            ctx.strokeStyle = K1.link
            ctx.stroke()
            ctx.save()
            ctx.rotate(-0.45)
            ctx.translate(33, 1)
            ctx.rotate(Math.PI / 2)
            arrow(ctx, 0, 4)
            ctx.restore()
            ctx.rotate(progress * Math.PI / 2)
        } else {
            // Keep both arrowheads outside the finger paths at every frame.
            const inside = radius + (small ? 14 : 11)
            const outside = Math.min(61, inside + 22)
            for (let side = 0; side < 2; ++side) {
                ctx.save()
                if (inward) ctx.scale(-1, 1)
                arrow(ctx, inward ? -inside : outside, outside - inside)
                ctx.restore()
                ctx.rotate(Math.PI)
            }
        }
        for (let i = 0; i < fingers; ++i) {
            const angle = i * 2 * Math.PI / fingers - (fingers > 2 ? Math.PI / 2 : 0)
            finger(ctx, radius * Math.cos(angle), radius * Math.sin(angle))
        }
    }

    function pressRing(ctx, x, y) {
        ctx.beginPath()
        ctx.arc(x, y, 8 + 9 * pressure, 0, 2 * Math.PI)
        ctx.strokeStyle = K1.titleLight
        ctx.lineWidth = small ? 4 : 2
        ctx.globalAlpha = pressure * 0.75
        ctx.stroke()
        ctx.globalAlpha = 1
    }

    function drawMouse(ctx) {
        const wheel = trigger.startsWith("wheel")
        const shell = ctx.createLinearGradient(-26, 0, 26, 0)
        shell.addColorStop(0, K1.field)
        shell.addColorStop(0.25, K1.paper)
        shell.addColorStop(0.64, K1.mist)
        shell.addColorStop(1, K1.field)
        const active = K1.titleLight
        const idle = K1.line
        const rim = K1.muted
        box(ctx, -27, -41, 54, 83, 26, K1.field, rim)
        box(ctx, -26, -40, 52, 78, 25, shell)
        for (const button of ["leftButton", "rightButton"]) {
            ctx.save()
            if (button === "rightButton") ctx.scale(-1, 1)
            ctx.beginPath()
            ctx.moveTo(-1, -40)
            ctx.quadraticCurveTo(-26, -39, -26, -14)
            ctx.lineTo(-26, -6)
            ctx.quadraticCurveTo(-16, -3, -1, -4)
            ctx.closePath()
            if (trigger === button) {
                ctx.globalAlpha = 0.35 + 0.65 * pressure
                ctx.fillStyle = active
                ctx.fill()
                ctx.globalAlpha = 1
            }
            ctx.strokeStyle = rim
            ctx.lineWidth = 1.2
            ctx.stroke()
            ctx.restore()
        }
        if (!small) {
            for (const button of ["extraButton", "sideButton"]) {
                const selected = trigger === button
                const x = selected ? -35 + 3 * pressure : -32
                const y = button === "extraButton" ? -9 : 7
                if (selected) pressRing(ctx, -29, y + 6.5)
                box(ctx, x, y, 7, 13, 3, selected ? active : idle, rim)
            }
        }
        const middle = trigger === "middleButton"
        const depth = middle ? pressure * 2 : 0
        if (middle) pressRing(ctx, 0, -20)
        box(ctx, -7, -32, 14, 24, 7, K1.muted)
        box(ctx, -5, -30 + depth, 10, 20 - depth, 5, middle || wheel ? active : idle, K1.paper)
        const direction = ({wheelRight: 0, wheelDown: 1, wheelLeft: 2, wheelUp: 3})[trigger]
        const offset = direction === 1 ? progress * 12 : direction === 3 ? -progress * 12 : 0
        for (let line = 0; line < 3; ++line) {
            const y = (12 + 4 * line + offset) % 12
            box(ctx, -2.5, -26 + y + depth, 5, 1.5, 0.5, K1.paper)
        }
        if (wheel) {
            ctx.translate(0, 16)
            ctx.rotate(direction * Math.PI / 2)
            arrow(ctx, 6 + progress * 8, 18)
        }
    }
}
