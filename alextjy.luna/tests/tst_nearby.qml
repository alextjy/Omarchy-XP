import QtTest
import "../lock/Nearby.js" as Nearby

TestCase {
    name: "Nearby"
    readonly property string pin: "1a".repeat(32)
    readonly property var options: Nearby.normalize({fingerprint: pin, mode: "touch", near: -60})

    function series(values, state = Nearby.initial()) {
        for (const value of values) state = Nearby.observe(state, value, state.last + 2000, options)
        return state
    }

    function test_disabled_by_default() {
        compare(Nearby.normalize({mode: "auto"}).mode, "off")
        compare(Nearby.normalize({fingerprint: pin, mode: "unknown"}).mode, "off")
        compare(Nearby.normalize({fingerprint: pin, mode: "lock", near: -200}).near, -61)
        compare(Nearby.normalize(null).mode, "off")
        compare(Nearby.display(pin), "1A1A 1A1A 1A1A 1A1A")
        compare(Nearby.calibration(-50), -55)
        compare(Nearby.calibration(-84), -85)
        compare(Nearby.calibration(-20), -35)
    }

    function test_weak_or_missing_before_arrival() {
        const state = series([-88, -88, -90, -55, -88, -90, -86])
        verify(!state.armed)
        verify(!Nearby.shouldLock(state, 120000, true))
        compare(Nearby.observe(state, 127, 16000, options), state)
        compare(Nearby.observe(state, -51, 1000, options), state)
    }

    function test_dropout_and_user_activity() {
        const state = series([-45, -51, -50, -88, -53])
        verify(state.armed)
        compare(state.level, -53)
        verify(!Nearby.shouldLock(state, state.last + 19999, true))
        verify(!Nearby.shouldLock(state, state.last + 21000, false))
        verify(Nearby.shouldLock(state, state.last + 21000, true))
        const returned = Nearby.observe(state, -50, state.last + 22000, options)
        verify(!returned.near)
        verify(!Nearby.shouldLock(returned, returned.last, true))
    }

    function test_hysteresis() {
        const state = series([-48, -53, -60, -62, -58, -70, -78, -72, -80, -75, -79, -76])
        verify(!Nearby.shouldLock(state, state.last - 1, true))
        verify(Nearby.shouldLock(state, state.last, true))
        verify(!Nearby.shouldLock(state, state.last, false))
        verify(!series([-52, -48, -63], state).near)
        const near = series([-52, -48, -53], state)
        verify(Nearby.mayReturn(near, "auto", near.last, 0))
        verify(!Nearby.mayReturn(near, "lock", near.last, near.last))
        verify(!Nearby.mayReturn(near, "touch", near.last, near.last - 6000))
        verify(!Nearby.mayReturn(near, "touch", near.last + 200, near.last + 100))
        verify(Nearby.mayReturn(near, "touch", near.last, near.last - 3000))
        verify(!Nearby.mayReturn(near, "touch", near.last + 6000, near.last + 6000))
        verify(!Nearby.mayReturn(near, "auto", near.last + 6000, 0))
    }

    function test_short_disconnect_keeps_departure_deadline_but_requires_new_proof() {
        const armed = series([-48, -49, -50])
        const lost = Nearby.disconnected(armed)
        verify(lost.armed)
        compare(lost.level, null)
        verify(!Nearby.shouldLock(lost, armed.last + 19999, true))
        verify(Nearby.shouldLock(lost, armed.last + 20000, true))
        const one = series([-51], lost)
        verify(!Nearby.mayReturn(one, "auto", one.last, 0))
        const two = series([-52], one)
        verify(!Nearby.mayReturn(two, "auto", two.last, 0))
        const three = series([-53], two)
        verify(Nearby.mayReturn(three, "auto", three.last, 0))
    }

    function test_new_readings_required_after_disconnect() {
        const state = series([-49, -52, -50])
        const first = Nearby.observe(state, -53, state.last + 7000, options)
        verify(!Nearby.mayReturn(first, "auto", first.last, 0))
        const second = series([-49], first)
        verify(!Nearby.mayReturn(second, "auto", second.last, 0))
        const third = series([-49], second)
        verify(Nearby.mayReturn(third, "auto", third.last, 0))
    }

    function test_lid_requires_new_strong_readings_after_open() {
        compare(Nearby.normalize({fingerprint: pin, mode: "lid"}).mode, "lid")
        compare(Nearby.normalize({mode: "lid"}).mode, "off")
        const old = series([-51, -48, -52])
        const opened = old.last + 100
        verify(!Nearby.mayReturn(old, "lid", opened, opened, 0))
        verify(!Nearby.mayReturn(old, "lid", opened, 0, opened))
        const partial = series([-50, -52], old)
        verify(!Nearby.mayReturn(partial, "lid", partial.last, 0, opened))
        const near = series([-60, -52, -50], Nearby.observe(Nearby.initial(), -90, opened, options))
        verify(Nearby.mayReturn(near, "lid", near.last, 0, opened))
        verify(!Nearby.mayReturn(near, "lid", near.last + 5001, 0, opened))
        const late = series([-54, -51, -50], Nearby.observe(Nearby.initial(), -85, opened + 24000, options))
        verify(!Nearby.mayReturn(late, "lid", opened + Nearby.lidWindowMs, 0, opened))
    }
}
