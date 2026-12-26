// Use the same path data for scalable artwork and fixed-size PNGs.
const { execFileSync } = require('node:child_process')
const { mkdirSync, writeFileSync } = require('node:fs')
const { join } = require('node:path')
const { names, svg } = require('./pearl.js')

function png(name, size) {
    return execFileSync('rsvg-convert', [], { input: svg(name, size), maxBuffer: 32 * 1024 * 1024 })
}

if (require.main === module) {
    const [, , directory, format = 'svg', size = '64', ...keys] = process.argv
    if (!directory || !['svg', 'png'].includes(format)) {
        console.error('Usage: node render.cjs DIRECTORY [svg|png] [PIXELS] [NAME ...]')
        process.exit(2)
    }
    const render = format === 'svg' ? svg : png
    mkdirSync(directory, { recursive: true })
    for (const name of keys.length ? keys : names()) {
        const bytes = render(name, Number(size))
        writeFileSync(join(directory, name + '.' + format), bytes)
    }
}

module.exports = { names, png, svg }
