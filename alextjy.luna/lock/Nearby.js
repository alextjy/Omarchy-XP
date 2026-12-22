.pragma library

var modes = ["off", "lid", "lock", "touch", "auto"]
var gap = 12
var lostMs = 20000
var freshMs = 5000
var lidWindowMs = 30000

function normalize(value) {
    const fingerprint = typeof value?.fingerprint === "string" && /^[0-9a-f]{64}$/.test(value.fingerprint)
        ? value.fingerprint : ""
    const mode = fingerprint && modes.includes(value.mode) ? value.mode : "off"
    const near = Number.isInteger(value?.near) && value.near >= -85 && value.near <= -35 ? value.near : -61
    return {fingerprint, mode, near, far: near - gap}
}

function display(fingerprint) {
    return fingerprint.slice(0, 16).toUpperCase().match(/.{4}/g)?.join(" ") ?? ""
}

function calibration(level) {
    return Math.max(-85, Math.min(-35, level - 5))
}

function initial() {
    return {samples: [], last: 0, level: null, armed: false, weakSince: 0, strongSince: 0}
}

// The last reading still starts the loss timeout. A new subscription
// must establish its own signal history before pairing or returning.
function disconnected(state) {
    return Object.assign(initial(), {armed: state.armed, last: state.last})
}

function fresh(state, now) {
    return state.last > 0 && now >= state.last && now - state.last <= freshMs
}

// A single reflection should neither start an absence nor authorize a return.
// Require the *raw* last three samples to agree before trusting a return.
function observe(state, level, now, options) {
    if (!Number.isInteger(level) || level < -126 || level >= 0 || now <= state.last) return state
    const continuous = fresh(state, now)
    const samples = continuous ? state.samples.slice(-2) : []
    samples.push(level)
    const median = samples.length === 3 ? samples.slice().sort((a, b) => a - b)[1] : null
    const strongSince = level >= options.near ? (continuous && state.strongSince) || now : 0
    const weakSince = median !== null && median <= options.far ? (continuous && state.weakSince) || now : 0
    const near = samples.length === 3 && samples.every(value => value >= options.near)
        && strongSince > 0 && now - strongSince >= 3000
    return {samples, level: median, last: now, armed: state.armed || near, strongSince, weakSince, near}
}

function shouldLock(state, now, idle) {
    if (!idle || !state.armed) return false
    if (now - state.last >= lostMs) return true
    return fresh(state, now) && state.weakSince > 0 && now - state.weakSince >= 8000
}

function mayReturn(state, mode, now, touched, openedAt) {
    if (!state.near || !fresh(state, now)) return false
    if (mode === "lid")
        return openedAt > 0 && state.strongSince > openedAt && now - openedAt < lidWindowMs
    return mode === "auto" || (mode === "touch" && touched > 0 && state.last >= touched && now - touched <= freshMs)
}
