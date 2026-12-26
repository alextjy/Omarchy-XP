// K1 Pearl. Shared 64-unit artwork for native resources and live Qt Quick icons.
// Each SVG owns its gradient definitions and can be rendered independently.
const colors = {
    blue: ['#5fc9ff', '#1876ee', '#1051c9'],
    cyan: ['#98f8ff', '#13bfed', '#0078d2'],
    green: ['#b5ef6c', '#5dc831', '#22973b'],
    teal: ['#81f3dc', '#00c3ad', '#038394'],
    amber: ['#fff197', '#ffbf31', '#ed8214'],
    coral: ['#ffb491', '#ff6648', '#d7352b'],
    violet: ['#c0b7ff', '#8866f6', '#5131be'],
    paper: ['#ffffff', '#f6faff', '#d6e5f9'],
    steel: ['#dfedff', '#a5bfdf', '#6285b7'],
    navy: ['#497aba', '#274e89', '#143674']
}
const ink = '#173f77'
const white = '#ffffff'
const clear = 'none'
const starShape = 'M32 3L41 21 61 24 46 38 50 58 32 49 14 58 18 38 3 24 23 21Z'
const paint = name => name in colors ? `url(#k1-${name})` : name
function path(d, fill, stroke = clear, width = 2.5) {
    return `<path d="${d}" fill="${paint(fill)}" stroke="${paint(stroke)}" stroke-width="${width}"/>`
}
const line = (d, color = white, width = 4) => path(d, clear, color, width)
function rect(x, y, w, h, r, fill, stroke = clear, width = 2.5) {
    return `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${paint(fill)}" stroke="${
        paint(stroke)}" stroke-width="${width}"/>`
}
function dot(x, y, r, fill, stroke = clear, width = 2.5) {
    return `<circle cx="${x}" cy="${y}" r="${r}" fill="${paint(fill)}" stroke="${
        paint(stroke)}" stroke-width="${width}"/>`
}
const group = (attrs, body) => `<g ${attrs}>${body}</g>`
const turn = (angle, body, x = 32, y = 32) => group(`transform="rotate(${angle} ${x} ${y})"`, body)
const inset = (body, x, y, size) => group(`transform="translate(${x} ${y}) scale(${size / 64})"`, body)
const tint = (opacity, body) => group(`opacity="${opacity}"`, body)
function material() {
    function stops(values) {
        return values.map((value, i) => `<stop offset="${i / (values.length - 1)}" stop-color="${value}"/>`)
            .join('')
    }
    const paints = new Map()
    function linear(id, values, x = .15, y = 1) {
        paints.set('#k1-' + id, compatiblePaint(
            `<linearGradient id="k1-${id}" x2="${x}" y2="${y}">${stops(values)}</linearGradient>`))
    }
    function sphere(id, values) {
        paints.set('#k1-' + id, compatiblePaint(
            `<radialGradient id="k1-${id}" cx="33%" cy="24%" r="78%">${stops(values)}</radialGradient>`))
    }
    for (const [name, tones] of Object.entries(colors)) {
        const [light, mid, dark] = tones
        linear(name, [light, light, mid, dark])
    }
    linear('casing', ['#ffffff', '#f4f7fd', '#d7e3f0', '#a0b3c9'], .23)
    linear('trim', ['#5c84b5', '#243b66', '#0a204c', '#1e3561'], .8)
    linear('sun', ['#fffece', '#ffed86', '#f9be34', '#df7a0c'])
    linear('envelope', ['#fffeca', '#ffdf77', '#ffbf32', '#f3a425'])
    linear('sky', ['#0857cc', '#198ff5', '#52c6ff', '#cbffff'])
    linear('grass', ['#d3f950', '#7fce27', '#329a14', '#107c26'], .15)
    linear('polish', ['#ffffffeb', '#ffffff48', '#ffffff09'], .25)
    linear('chrome', ['#243b66', '#719ed1', '#ebf5ff', '#426aaf', '#142f63'], 1, 0)
    linear('edge', ['#f9e5a0', '#dc8114', '#a44909'])
    sphere('ocean', ['#b4f9ff', '#50c4ff', '#1387ed', '#074cc4', '#032c89'])
    sphere('land', ['#e6ff79', '#b5ed5b', '#6ace27', '#248515'])
    sphere('sapphire', ['#b8f7ff', '#52dbff', '#008bfd', '#024ba9'])
    sphere('cherry', ['#ffb092', '#ff673c', '#bf200b'])
    sphere('lime', ['#f2ffcf', '#adf64a', '#5bcc1d', '#1c8e13', '#096323'])
    sphere('shade', ['#1a264951', '#1b315400'])
    return paints
}

const fill = name => `url(#k1-${name})`
const oval = (cx, cy, rx, ry, color) =>
    `<ellipse cx="${cx}" cy="${cy}" rx="${rx}" ry="${ry}" fill="${paint(color)}"/>`
const shadow = oval(36, 58, 28, 6, fill('shade'))
const shine = path('M10 23C13 2 46 0 53 16Q27 13 10 32Z', fill('polish'))
const orb = (tone, rim) => dot(32, 33, 29, tone, rim, 1.5) + shine
function objects() {
    const edge = clear
    const rim = '#6789b7'
    const o = {}
    o.sheet = path('M11 9Q11 4 17 4H39L53 18V55Q53 60 48 60H16Q11 60 11 55Z', 'paper', rim) +
        path('M39 4V15Q39 19 43 19H53Z', 'cyan', edge) + line('M20 30H43M20 39H43M20 48H34', '#628bc0', 3.5)
    const tab = path('M4 51V13Q4 8 10 8H23Q26 8 30 13H51Q57 13 57 19V51Z', fill('sun'), '#bb6b06', 1.5)
    const flap =
        path('M3 28Q3 23 9 23H56Q62 23 61 29L58 51Q57 56 52 56H11Q6 56 6 51Z', fill('envelope'), '#da8307', 1.5)
    const sheets = rect(8, 17, 45, 25, 2, 'paper', '#c48325', 1) + line('M10 20H51', '#b9d6f2', 1.5)
    const front = group('transform="translate(0 2)"', flap) + flap + line('M8 26H56', '#fff9bc', 2) +
        path('M7 29H57L56 36Q27 30 7 46Z', '#ffffff36')
    o.folder = shadow + tab + sheets + front
    o.photo = rect(4, 10, 56, 47, 6, 'navy') + rect(4, 7, 56, 47, 6, fill('sky'), '#426896', 1.8) +
        dot(43, 22, 7, fill('sun')) +
        path('M5 43L22 26Q24 24 27 27L42 41 50 34 59 42V49Q59 53 54 53H10Q5 53 5 49Z', fill('grass')) +
        path('M7 12Q7 9 11 9H55Q58 9 58 14V19L7 30Z', fill('polish'))
    o.lcd = shadow + rect(26, 43, 12, 12, 1, fill('chrome')) + rect(13, 53, 38, 5, 2, 'steel', ink, 1) +
        rect(2, 7, 60, 40, 5, 'navy', ink, 1.6) + rect(6, 11, 52, 31, 2, fill('sky')) +
        rect(19, 16, 32, 22, 2, 'paper', ink, 1.5) + rect(19, 16, 32, 6, 2, 'blue') +
        line('M24 26H40M24 31H34', '#799aca', 2.4) + dot(47, 19, 1.6, 'coral')
    o.laptop = rect(8, 9, 48, 38, 5, 'navy', edge) + rect(12, 13, 40, 29, 2, 'blue') +
        path('M8 46H56L62 52Q62 56 56 56H8Q2 56 2 52Z', 'steel', edge) + line('M26 50H38', white, 2)
    o.tower = rect(14, 3, 36, 58, 6, 'navy', edge) + rect(19, 9, 26, 8, 2, 'steel') +
        line('M21 24H43', '#7194ce', 3) + dot(32, 46, 5, 'green')
    o.phone = rect(14, 2, 36, 60, 8, 'navy', edge) + rect(18, 7, 28, 49, 5, 'cyan') +
        path('M18 41L46 20V51Q46 56 41 56H23Q18 56 18 51Z', 'blue') + line('M28 8H36', ink, 3)
    o.drive = path('M4 39L12 15Q13 10 18 10H46Q51 10 52 15L60 39Z', 'steel', edge) +
        rect(4, 33, 56, 21, 5, 'navy', edge) + line('M13 43H31', '#a6ccff', 4) + dot(49, 43, 3.5, 'green')
    o.globe = shadow + dot(32, 32, 28, fill('ocean'), '#1454aa', 1.8) +
        line('M32 5C14 15 14 49 32 59C50 49 50 15 32 5ZM6 32H58M12 15Q32 24 52 15M12 49Q32 40 52 49',
            '#e0fcff', 3.3) + tint(.5, shine)
    o.plug = path('M14 34V9H23V4H41V9H50V35L40 44H24Z', 'cyan', edge) + rect(12, 27, 40, 12, 3, 'blue', edge) +
        line('M23 13V21M32 13V21M41 13V21', '#fff0a5', 4) + line('M32 44V50Q32 57 23 57H15', ink, 6)
    o.router = shadow + line('M13 34L9 7M51 34L55 7', ink, 6) +
        line('M12 30L9 7M50 30L54 7', '#91bbf8', 2) +
        path('M3 40L11 26Q12 24 16 24H48Q52 24 53 26L61 40Z', 'steel', ink, 1.6) +
        rect(3, 37, 58, 18, 5, 'navy', ink, 1.4) + line('M9 39H55', '#86c5ff', 1.6) +
        [13, 23, 33].map(x => dot(x, 46, 3, fill('lime'))).join('') + rect(44, 44, 10, 4, 2, 'cyan')
    o.pen = turn(
        40,
        rect(24, 2, 16, 45, 4, 'amber', edge) + rect(24, 3, 16, 10, 3, 'coral', edge) +
            path('M24 46H40L32 62Z', '#ffd59b', edge) + path('M28 54H36L32 62Z', ink) +
            line('M28 17V42', white, 2))
    o.pad = rect(10, 6, 44, 54, 6, 'amber', edge) + rect(14, 11, 36, 44, 3, 'paper', edge) +
        rect(21, 3, 22, 13, 4, 'navy', edge) + line('M21 26H42M21 35H39M21 44H34', '#7ca2ce', 3)
    o.book = rect(8, 5, 48, 55, 6, 'blue', edge) + rect(12, 48, 43, 9, 3, 'paper', edge) +
        line('M17 8V45', '#90dcff', 3) + rect(24, 16, 24, 12, 2, 'paper', edge)
    o.menu = rect(4, 7, 56, 50, 7, 'blue', edge) + rect(8, 19, 48, 33, 3, 'paper', edge) +
        line('M17 28H45M17 36H39M17 44H32', '#6087b9', 3)
    o.window = rect(4, 8, 56, 48, 6, 'blue', edge) + rect(9, 21, 46, 30, 3, 'paper', edge) +
        dot(50, 14, 3, 'coral', edge)
    o.lens =
        line('M39 40L56 57', ink, 9) + dot(25, 25, 18, 'cyan', ink, 4) + line('M15 23Q17 16 24 15', white, 4)
    o.star = path(starShape, 'amber', '#d68500', 2.5)
    o.play = path('M13 10Q13 4 19 7L56 28Q62 32 56 36L19 57Q13 60 13 54Z', 'green', edge)
    o.arrow = path('M4 24H33V8L60 32 33 56V40H4Z', 'green', edge)
    o.check = line('M9 32L25 48 55 14', '#269838', 9)
    o.back = dot(32, 32, 28, 'green', edge) + line('M29 18L15 32 29 46M16 32H48', white, 6)
    o.next = turn(180, o.back)
    o.refresh = line('M53 24A22 22 0 1 0 51 44', ink, 6) + path('M33 28L58 29 57 4Z', 'blue', edge)
    o.gear = Array.from({length: 8}, (_, i) => turn(45 * i, rect(26, 3, 12, 15, 2, 'navy'))).join('') +
        dot(32, 32, 22, 'steel', ink, 3) + dot(32, 32, 9, 'paper', ink, 3)
    o.clock = dot(32, 32, 27, 'paper', ink, 4) + line('M32 14V32L44 40', ink, 5) + dot(32, 32, 4, 'coral')
    o.mouse = rect(13, 3, 38, 58, 18, 'paper', rim) + line('M14 28H50M32 4V22', rim, 3) +
        rect(28, 11, 8, 14, 4, 'blue')
    o.keys = rect(2, 13, 60, 38, 5, 'navy', edge) +
        [20, 29].map(y => [9, 19, 29, 39, 49].map(x => rect(x, y, 6, 6, 1, 'paper')).join('')).join('') +
        rect(18, 40, 28, 5, 2, 'paper')
    o.speaker =
        path('M4 24H17L34 9V55L17 40H4Z', 'amber', edge) + line('M43 22Q51 32 43 42M51 14Q66 32 51 50', ink, 4)
    o.bin = path('M10 17H54L49 54Q48 59 42 59H22Q16 59 15 54Z', 'paper', rim) +
        rect(6, 12, 52, 8, 3, 'steel', edge) + rect(23, 5, 18, 7, 3, 'navy', edge) +
        line('M26 28L27 48M38 28L37 48', '#5c87b6', 4)
    o.lock = path('M17 30V21A15 15 0 1 1 47 21V30', clear, ink, 6) + rect(8, 24, 48, 35, 7, 'amber', edge) +
        line('M32 38V47', ink, 6)
    o.power = rect(5, 5, 54, 54, 13, 'coral', edge) + line('M21 21A17 17 0 1 0 43 21M32 14V32', white, 6)
    o.music = path('M17 44V13L53 5V46H46V21L24 26V48Z', 'blue', edge) + dot(15, 48, 10, 'blue', edge) +
        dot(44, 44, 10, 'blue', edge)
    o.signal = [0, 1, 2, 3].map(i => rect(5 + i * 14, 44 - i * 13, 10, 13 + i * 13, 3, 'green', edge)).join('')
    o.pin = line('M32 34L32 60', ink, 4) +
        path('M18 6H46L42 14V30Q52 34 53 42H11Q12 34 22 30V14Z', fill('cherry'), '#962313', 1.6) +
        oval(32, 7, 14, 4, 'coral') + line('M26 14V28M17 38H33', '#ffcaab', 3)
    o.up = turn(-90, o.arrow)
    o.calendar = rect(6, 9, 52, 49, 6, 'paper', rim) + rect(6, 9, 52, 14, 4, 'coral', edge) +
        line('M18 5V14M46 5V14', ink, 5) + rect(16, 30, 12, 10, 2, 'blue') +
        line('M36 34H47M17 47H47', '#6d95bd', 3)
    o.toolbox = rect(20, 8, 24, 18, 5, clear, ink, 5) + rect(4, 18, 56, 37, 6, 'coral', edge) +
        line('M6 34H58', ink, 3) + rect(26, 29, 12, 11, 2, 'amber', edge)
    o.card = rect(4, 10, 56, 44, 6, 'paper', rim) + dot(21, 27, 7, 'blue') +
        path('M10 45Q12 30 21 34Q30 30 32 45Z', 'blue') + line('M38 25H50M38 35H48', rim, 3)
    o.box = path('M5 15L32 4 59 15V48L32 60 5 48Z', 'amber', edge) +
        path('M32 26L59 15V48L32 60Z', '#ee9019', edge) + path('M5 15L32 4 59 15 32 26Z', '#ffdc83', edge) +
        path('M16 11L24 7 50 18V31L42 35V22Z', '#fff4ce')
    o.shield = path('M32 3Q44 10 58 10V27Q56 49 32 61Q8 49 6 27V10Q20 10 32 3Z', 'green', edge) +
        line('M19 30L29 40L45 22', white, 6)
    o.widgets = rect(4, 4, 26, 31, 5, 'blue', edge) + rect(34, 4, 26, 20, 5, 'amber', edge) +
        rect(4, 39, 26, 21, 5, 'teal', edge) + rect(34, 28, 26, 32, 5, 'green', edge)
    o.touch = inset(o.mouse, 0, 1, 56) + inset(turn(-43, o.arrow), 24, 11, 41)
    o.tasks = o.pad + inset(o.check, 22, 15, 43)
    o.apps = [5, 35].map((x, column) => [6, 35].map((y, row) =>
        rect(x, y, 24, 23, 5, [['blue', 'green'], ['amber', 'teal']][column][row])).join('')).join('')
    o.edit = inset(o.sheet, -2, 0, 60) + inset(o.pen, 18, 12, 48)
    o.copy = rect(6, 5, 36, 43, 6, 'blue', edge) + rect(21, 19, 37, 40, 5, 'paper', rim) +
        line('M30 32H48M30 41H44', '#6c92bd', 3)
    o.help =
        dot(32, 32, 28, 'blue', edge) + line('M21 23C21 10 43 10 43 23C43 31 32 30 32 38M32 48V49', white, 6)
    o.close = line('M12 12L52 52M52 12L12 52', '#da4524', 9)
    o.ok = dot(32, 32, 28, 'green', edge) + line('M17 32L27 43 47 20', white, 6)
    o.palette = shadow + ['blue', 'green', 'amber', 'coral'].map((tone, index) => turn(90 - index * 30,
        rect(5, 5, 18, 54, 4, 'paper', '#546e9c', 1.5) + rect(7, 7, 14, 34, 2, tone) +
        line('M8 18H20M8 30H20', '#ffffffb0', 1.5), 14, 50)).join('') + dot(14, 50, 3.4, 'navy')
    o.pc = rect(36, 5, 24, 48, 4, 'navy', ink, 1.5) + line('M42 12H54M42 18H54', '#badbfa', 3) +
        dot(53, 44, 3.5, fill('lime')) + inset(monitor(true), 0, 13, 50)
    o.remote = inset(o.drive, 0, 0, 56) + inset(o.globe, 28, 28, 36)
    o.thumb = inset(o.drive, 0, 0, 56) + inset(o.plug, 28, 24, 36)
    o.resources = rect(3, 9, 58, 46, 7, 'steel', rim) + rect(7, 13, 50, 37, 4, 'navy') +
        line('M11 33H20L25 20L34 44L40 28L45 33H53', '#9dfb7f', 4)
    o.vault = inset(o.drive, 0, 6, 60) + inset(o.lock, 18, -2, 46)
    o.sharing = inset(o.globe, 0, 0, 53) + inset(o.arrow, 19, 24, 46)
    o.privacy = inset(o.folder, 0, -2, 56) + inset(o.lock, 22, 17, 43)
    o.archive = inset(o.box, 0, 1, 59) + inset(o.gear, 31, 31, 32)
    o.bluetooth = dot(32, 32, 29, 'blue', ink, 2) + line('M18 19L44 43L30 54V10L44 21L18 45', white, 4)
    o.wifi = line('M5 21Q32 -1 59 21M13 31Q32 15 51 31M21 41Q32 32 43 41', fill('sapphire'), 7) +
        dot(32, 51, 5, 'blue')
    o.storage = inset(o.drive, 0, 1, 60) + inset(o.lens, 26, 16, 40)
    makePlaces(o, edge)
    return o
}

function makePlaces(o, edge) {
    const badges = {
        documents: o.sheet,
        pictures: o.photo,
        download: turn(90, o.arrow),
        audio: o.music,
        video: o.play
    }
    for (const [name, art] of Object.entries(badges)) {
        o[name] = inset(o.folder, 0, -1, 57) + inset(art, 18, 16, 46)
    }
    const cities = {
        tokyo: ['blue', line('M21 47L32 12 43 47M23 37H41M26 27H38', white, 3.5)],
        hk: ['violet', path('M15 47V28L28 17V47M32 47V10L45 22V47M49 47V30H54V47Z', white)],
        osaka: ['teal', path('M14 44L21 34H43L50 44Z M17 31L25 21H39L47 31Z M23 18L32 10 41 18Z', white)],
        sg: ['cyan', line('M18 42L21 22M31 42L33 22M45 42L44 22M12 19Q32 23 52 16', white, 5)],
        sea: ['blue', line('M25 46L32 27 39 46M32 26V10M19 21H45M24 26H40', white, 3.5)],
        de: ['green', path('M15 44V27H23V44M27 44V18L35 10V44M39 44V23H47V44Z', white)]
    }
    for (const [city, [tone, landmark]] of Object.entries(cities)) {
        o[city] = dot(32, 32, 28, tone, edge) + landmark + line('M14 46H50', white, 3)
    }
}

function monitor(small) {
    const base = oval(33, 56, 19, 4.6, fill('trim')) + oval(33, 54, 18, 4.3, fill('casing')) +
        path('M26 40H39L41 54Q34 57 24 54Z', fill('chrome'))
    const body = rect(3, 6, 57, 43, 6, fill('trim'), ink, 1.4) +
        rect(3, 4, 57, 42, 6, fill('casing'), '#59759d', 1.4) + line('M7 7H54', '#ffffffcc', 1.6)
    const display = rect(7, 9, 49, 31, 3, fill('sky'), ink, 1.9) +
        path('M8 31Q20 20 38 27T55 24V37Q55 39 52 39H11Q8 39 8 36Z', fill('grass')) +
        path('M8 34Q44 26 55 32V36Q55 39 52 39H11Q8 39 8 36Z', '#247e125c')
    const glassTop = path('M8 13Q8 10 12 10H48L8 24Z', fill('polish'))
    const details = small ? '' :
        line('M12 19H18M16 17H23M32 17H35', '#ffffffc7', 2) + dot(51, 43, 1.6, '#2cb538') +
        line('M9 43H17', '#a0adbd', 1.6)
    const face = body + display + glassTop + details
    return shadow + base + face
}
function earth() {
    const land = path(
        'M9 20Q16 8 31 6L35 10 27 14 28 18 21 21 18 27 25 27 31 32 36 33 32 42 27 45 26 55 21 47 20 36 12 33Z M38 7Q52 10 58 26L51 22 47 24 42 20 37 18 41 13Z M47 26L59 30Q60 43 48 52L43 41 38 37 40 30Z',
        fill('land'), '#238f4c', .8)
    const globe = dot(32, 32, 28, fill('ocean'), '#1454aa', 1.7) + land
    const rim = line('M16 14Q24 6 36 7', '#ffffffbb', 2) + line('M48 51Q39 59 26 57', '#78c6ffb0', 1.7)
    return shadow + globe + rim + tint(.65, shine)
}
function palette(small) {
    const body = 'M35 5C17 5 4 17 4 33S18 59 36 56Q46 55 42 44Q39 36 51 34Q63 32 58 20Q52 5 35 5Z'
    const base = path(body, fill('envelope'), '#bc7318', 1.5)
    const paintDrops = [[15, 32, 'sapphire'], [24, 19, 'cherry'], [43, 17, 'lime'], [29, 43, 'edge']]
        .map(([x, y, color]) => dot(x, y + 1, 6.8, '#58392f45') + dot(x, y, 6.3, fill(color)) +
            oval(x - 1.7, y - 2.5, 2.7, 1.2, '#ffffffa8')).join('')
    const art = group('transform="translate(0 3)"', path(body, fill('edge'))) + base +
        line('M10 22Q19 5 39 9', '#fffdf3b0', 2) + paintDrops
    const brush = turn(
        -6,
        path('M31 45L53 10Q58 4 62 12L39 49Z', fill('sapphire'), ink, 1.4) +
            path('M31 42Q18 42 15 58Q30 62 38 49Z', fill('trim')) +
            path('M30 43L38 31 46 37 38 49Z', fill('chrome')) + line('M41 31L56 11', '#adf4ff', 1.5))
    return small ? art : shadow + inset(art, 0, 0, 58) + brush
}
function wirelessGateway() {
    const radio = line('M12 15Q32 -2 52 15M20 23Q32 13 44 23', '#1458a8', 6) +
        line('M12 13Q32 -3 52 13M20 21Q32 11 44 21', '#76dfff', 2) + dot(32, 28, 4, fill('lime'))
    const box = path('M3 43L10 34Q12 32 17 32H47Q53 32 54 35L61 43Z', fill('casing'), '#3469a7', 1.5) +
        rect(3, 40, 58, 17, 5, 'blue', '#073c8e', 1.6) + line('M8 42H56', '#9ceaff', 1.6) +
        dot(13, 49, 2.7, fill('lime')) + dot(22, 49, 2.7, fill('sun')) + rect(41, 47, 12, 4, 2, fill('casing'))
    return shadow + radio + box
}
function entrances(o, small) {
    const note = rect(8, 8, 45, 52, 6, fill('edge')) + rect(8, 4, 45, 53, 5, fill('sun'), '#b6791c', 1.6) +
        rect(14, 10, 34, 42, 2, fill('casing')) + rect(14, 8, 34, 41, 2, 'paper') +
        [15, 27, 39].map(y => rect(4, y, 14, 5, 2.5, fill('chrome'), ink, 1)).join('') +
        line('M23 19H41M23 27H38M23 35H32', '#6688b7', 2.6)
    const pencil = turn(-8, inset(o.pen, 18, 13, 51))
    let start = orb(fill('lime'), '#236d09')
    const play = 'M23 19Q23 15 27 17L48 30Q51 32 48 34L27 47Q23 49 23 45Z'
    start += group('transform="translate(0 2)"', path(play, '#0956169e')) + path(play, white)
    return {
        theme: palette(small), files: monitor(small), network: earth(), proxy: wirelessGateway(),
        shelf: shadow + note + (small ? '' : pencil), start
    }
}

const art = objects()
Object.assign(art, entrances(art, false))
const compact = entrances(art, true)

const badge = (base, mark) => inset(base, 0, 0, 56) + inset(mark, 24, 23, 40)
const pearl = fill('casing')
const sapphire = fill('sapphire')
const edge = '#456699'

art.home = shadow + rect(12, 23, 40, 34, 4, pearl, edge, 2) + rect(25, 35, 14, 22, 2, 'blue', '#1454aa', 1.8) +
    path('M3 29L29 6Q32 3 35 6L61 29L55 35L32 15L9 35Z', 'coral', '#a0342a', 1.8) +
    line('M10 26L32 7L51 23', '#ffdcba', 1.6)
art.camera = rect(19, 8, 26, 12, 3, 'navy') + rect(3, 14, 58, 40, 7, pearl, edge, 2) +
    rect(5, 24, 54, 19, 2, 'blue') + dot(32, 34, 16, fill('chrome'), ink, 2) +
    dot(32, 34, 12, sapphire, ink, 2) + dot(28, 29, 3, white) + dot(51, 19, 2, 'coral')
art.shortcut = rect(3, 3, 58, 58, 9, pearl, edge, 3) +
    path('M12 51Q12 21 33 21V11L55 26L33 41V31Q20 31 12 51Z', 'blue', ink, 2)
art.pointer = path('M11 4L53 36L36 37L46 55L35 60L25 42L12 55Z', pearl, ink, 3)
art.bolt = path('M27 4H51L35 25H54L14 61L25 36H9Z', fill('sun'), '#a35708', 2)
art.add = dot(32, 32, 28, fill('lime'), '#276215', 2) + line('M32 16V48M16 32H48', white, 7)
art.remove = dot(32, 32, 28, fill('cherry'), '#902a10', 2) + line('M20 20L44 44M44 20L20 44', white, 7)
art.info = dot(32, 32, 28, sapphire, '#114385', 2) + dot(32, 18, 4, white) + line('M32 30V47', white, 7)
art.warning = shadow + path('M28 8Q32 1 36 8L61 52Q64 58 56 58H8Q1 58 3 52Z',
    fill('sun'), '#ae5b08', 2.5) + line('M9 49L32 9L55 49', '#fff8c9', 2) +
    path('M28 23H36L35 40H29Z', ink) + dot(32, 48, 3.6, ink)
art.cut = path('M27 32L8 4Q17 3 23 11L35 29L44 41L38 45Z', pearl, edge, 2) +
    path('M26 43L20 39L42 10Q48 3 55 4L37 32Z', pearl, edge, 2) + dot(32, 31, 3, ink) +
    dot(17, 48, 10, 'none', '#eb4a23', 6) + dot(46, 48, 10, 'none', '#eb4a23', 6)
art.newfolder = badge(art.folder, art.add)
art.copyto = badge(art.folder, art.copy)
art.move = badge(art.folder, art.arrow)
art.favoriteFolder = badge(art.folder, art.star)
art.projects = badge(art.folder, art.toolbox)
art.backups = badge(art.folder, art.clock)
art.templates = badge(art.folder, art.sheet)
art.shared = badge(art.folder, art.globe)
art.folders = badge(art.folder, art.folder)
art.opened = inset(art.folder, 2, -2, 60) +
    path('M9 55L14 34Q15 30 21 30H58Q63 30 62 34L56 53Q55 57 50 57H12Z', fill('envelope'), '#cd8006', 2)
art.full = turn(-17, inset(art.sheet, 1, -2, 44)) + turn(15, inset(art.photo, 20, -2, 44)) +
    inset(art.bin, 0, 10, 54) + inset(art.refresh, 22, 24, 35)
art.font = rect(6, 5, 52, 54, 5, pearl, edge, 2) + line('M16 48L31 16H33L48 48M22 38H42', '#144ca2', 6)
art.rotateRight = turn(-25, art.refresh)
art.rotateLeft = '<g transform="translate(64 0) scale(-1 1)">' + art.rotateRight + '</g>'
art.undo = path('M5 25L27 7V18Q56 16 57 51Q50 31 27 33V44Z', 'green', '#237339', 2)
art.zoomIn = art.lens + line('M16 25H34M25 16V34', ink, 3.5)
art.zoomOut = art.lens + line('M16 25H34', ink, 3.5)
art.clip = badge(art.pad, art.sheet)
art.properties = badge(art.sheet, art.gear)
art.film = rect(3, 9, 58, 46, 5, 'navy', ink, 2) + rect(11, 13, 42, 38, 3, 'blue') +
    path('M24 20L45 32L24 44Z', white) +
    [6, 55].map(x => [16, 26, 36, 46].map(y => rect(x, y, 4, 5, 1, white)).join('')).join('')
art.html = badge(art.sheet, art.globe)
art.install = badge(art.box, art.add)
art.updates = badge(art.box, art.refresh)
art.blank = rect(10, 3, 44, 57, 5, pearl, edge, 2) + line('M15 9H49', white, 3)
art.mail = rect(3, 11, 58, 43, 6, fill('envelope'), '#a96d0b', 2) +
    path('M5 15L28 34Q32 38 36 34L59 15Z', pearl, '#bf8115', 2)
art.display = badge(art.lcd, art.gear)
art.terminal = rect(3, 7, 58, 50, 6, pearl, edge, 2) + rect(7, 12, 50, 40, 4, 'navy') +
    line('M15 23L23 31L15 39M30 40H44', white, 4)
art.chip = [14, 26, 38, 50].map(offset => line(`M${offset} 4V60M4 ${offset}H60`, edge, 4)).join('') +
    rect(9, 9, 46, 46, 6, pearl, edge, 2) + rect(17, 17, 30, 30, 4, 'blue') + dot(23, 23, 2, white)
art.ram = rect(3, 14, 58, 37, 4, 'green', '#276215', 2) +
    [9, 26, 43].map(x => rect(x, 20, 12, 19, 2, 'navy')).join('') +
    [11, 19, 27, 35, 43, 51].map(x => line(`M${x} 45V51`, '#ffde78', 4)).join('')
art.gpu = badge(art.lcd, art.chip)
art.energy = rect(21, 3, 22, 11, 3, 'navy') + rect(11, 9, 42, 51, 7, pearl, edge, 2) +
    rect(15, 24, 34, 31, 4, 'green') + inset(art.bolt, 9, 9, 48)

// The brighter pane locates the first view. At toolbar sizes preserve
// the partition lines and the silhouette before any surface highlights.
function paneIcon(columns, rows) {
    let body = rect(3, 7, 58, 50, 5, pearl, ink, 3)
    const w = 56 / columns
    const h = 48 / rows
    body += rect(5, 9, w - 2, h - 2, 2, 'blue')
    for (let x = 1; x < columns; ++x) {
        const at = 4 + w * x
        body += line('M' + at + ' 8V56', ink, 3)
    }
    for (let y = 1; y < rows; ++y) {
        const at = 8 + h * y
        body += line('M4 ' + at + 'H60', ink, 3)
    }
    return body
}
for (const [columns, rows] of [[1, 1], [2, 1], [3, 1], [4, 1], [1, 2], [1, 3], [1, 4], [2, 2], [3, 2]]) {
    art['layout' + columns + 'x' + rows] = paneIcon(columns, rows)
}
art.tiles = [5, 35].map(x => [6, 35].map(y => rect(x, y, 24, 23, 4, 'blue', ink, 1.5)).join('')).join('')
art.list = [8, 26, 44].map(y => rect(4, y, 12, 12, 2, 'blue', ink, 1.5) +
    rect(22, y + 2, 38, 8, 2, 'navy')).join('')
art.sort = [0, 1, 2].map(i => rect(3, 9 + 15 * i, 43 - i * 10, 8, 2, 'navy')).join('') +
    path('M42 24H52V42H62L47 59 32 42H42Z', 'blue', ink, 1.5)

// SVG Tiny readers need separate opacity attributes for translucent paint.
function compatiblePaint(markup) {
    return markup.replace(/(stop-color|fill|stroke)="(#[0-9a-f]{6})([0-9a-f]{2})"/gi,
        (attribute, kind, rgb, alpha) => {
            const prefix = kind === 'stop-color' ? 'stop' : kind
            return kind + '="' + rgb + '" ' + prefix + '-opacity="' + parseInt(alpha, 16) / 255 + '"'
        })
}

// Only include the paints referenced by each shape. Keep the source
// order so the standalone files and the in-process SVGs are identical.
const materials = material()
const catalog = new Map()
function markup(name, size) {
    const small = size <= 22 && compact[name]
    const key = small ? name + '-small' : name
    if (!catalog.has(key)) {
        const shape = compatiblePaint(small || art[name])
        const references = new Set(shape.match(/#k1-[a-z]+/g) || [])
        const used = []
        materials.forEach((value, id) => {
            if (references.has(id)) used.push(value)
        })
        catalog.set(key, '<defs>' + used.join('') + '</defs>' + shape)
    }
    return catalog.get(key)
}

function names() {
    return Object.keys(art).sort()
}

function svg(name, size = 64) {
    if (!Number.isInteger(size) || size < 1 || size > 4096)
        throw new RangeError('Expected a pixel size from 1 to 4096')
    if (!Object.prototype.hasOwnProperty.call(art, name))
        throw new Error('Unknown K1 icon: ' + name)
    return '<svg xmlns="http://www.w3.org/2000/svg" width="' + size + '" height="' + size +
        '" viewBox="0 0 64 64" stroke-linecap="round" stroke-linejoin="round">' +
        markup(name, size) + '</svg>'
}

if (typeof module !== 'undefined') module.exports = { names, svg }
