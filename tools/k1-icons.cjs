// Generate the assets with their public application filenames.
const { readFileSync, writeFileSync, mkdirSync } = require('node:fs')
const { join } = require('node:path')
const { png } = require('../k1/icons/render.cjs')
const mapping = require('../alextjy.luna/icons.json')

const root = join(__dirname, '..', 'alextjy.luna')
const outputs = new Map()
const rendered = new Map()
for (const [group, entries] of Object.entries(mapping)) {
    const small = group === 'files/art-small'
    const directory = small ? 'files/art' : group
    if (!['art', 'files/art', 'lock', 'fcitx5'].includes(directory)) throw Error(group)
    for (const [name, key] of Object.entries(entries)) {
        if (!/^[a-z][a-z0-9-]*$/.test(name)) throw Error(name)
        const path = join(root, directory, name + (small ? '-sm.png' : '.png'))
        if (outputs.has(path)) throw Error('Duplicate icon: ' + path)
        const size = small || group === 'fcitx5' ? 16 : 96
        const id = key + '-' + size
        if (!rendered.has(id)) rendered.set(id, png(key, size))
        outputs.set(path, rendered.get(id))
    }
}

// Standalone Widgets projects get these four native message icons even
// when the consuming application supplies no artwork of its own.
const standard = join(__dirname, '..', 'k1/icons/standard')
if (!process.argv.includes('--check')) mkdirSync(standard, { recursive: true })
for (const name of ['info', 'warning', 'remove', 'help']) {
    outputs.set(join(standard, name + '.png'), rendered.get(name + '-96') || png(name, 96))
}
for (const [path, data] of outputs) {
    if (process.argv.includes('--check')) {
        if (!data.equals(readFileSync(path))) throw Error('Stale icon: ' + path)
    } else {
        writeFileSync(path, data)
    }
}
console.log(outputs.size + ' K1 images from ' + rendered.size + ' object/size combinations')
