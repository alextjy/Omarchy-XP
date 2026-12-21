// One engine per batch. Keep plugin diagnostics off the result channel.
import { Console } from 'node:console'
import { createRequire } from 'node:module'
import { createInterface } from 'node:readline'
import { pathToFileURL } from 'node:url'

globalThis.console = new Console(process.stderr)
const entry = createRequire(process.argv[1]).resolve('..')
const { PicGo } = await import(pathToFileURL(entry))
const client = await PicGo.create()
const lines = createInterface({ input: process.stdin, crlfDelay: Infinity })

for await (const line of lines) {
  const { path, picBed, configName } = JSON.parse(line)
  let result = []
  try {
    const images = await client.upload([path], { picBed, configName })
    if (Array.isArray(images)) result = images.map(image => image.imgUrl)
  } catch {
    // Provider errors may contain credentials. Only return validated result fields.
  }
  const success = result.length === 1 && !!result[0]
  process.stdout.write(JSON.stringify({ success, result }) + '\n')
}
