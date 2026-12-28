// Temporary input for the native pack replays. Only the JSON is checked in.
import { createHash } from 'node:crypto'
import { lstatSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs'
import { join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { encode, surface, tile } from '../tools/png.mjs'

const colors = ['ffae43', 'ef7090', '78bf47', 'ab82eb', 'ff7751', 'ffca31', '638fee', 'eb62c9', '34ca8d']

function grid(stage) {
  const source = new URL('./fixtures/grid-' + stage + '.json', import.meta.url)
  const manifest = JSON.parse(readFileSync(source, 'utf8'))
  const { cell, columns, rows } = manifest
  const atlas = surface(columns * cell, rows * cell)
  for (let i = 0; i < columns * rows; i++) {
    const rgba = Buffer.from(colors[i] + 'ff', 'hex')
    const left = i % columns * cell, top = Math.floor(i / columns) * cell
    for (let y = 16; y < 112; y++) {
      const start = ((top + y) * atlas.width + left + 24) * 4
      atlas.data.fill(rgba, start, start + 80 * 4)
    }
  }
  const files = { 'atlas.png': encode(atlas), 'portrait.png': encode(tile(atlas, 0, cell)) }
  // zlib builds may differ. The native loader verifies the emitted bytes.
  for (const [name, bytes] of Object.entries(files)) {
    manifest.sha256[name] = createHash('sha256').update(bytes).digest('hex')
  }
  files['manifest.json'] = JSON.stringify(manifest, null, 2) + '\n'
  return files
}

export function writeGrids(directory) {
  const root = resolve(directory)
  const entry = lstatSync(root, { throwIfNoEntry: false })
  if (entry && (!entry.isDirectory() || readdirSync(root).length)) {
    throw new Error('Expected an empty directory without a symbolic link')
  }
  if (!entry) mkdirSync(root)
  for (const stage of ['a', 'b']) {
    const dir = join(root, stage)
    mkdirSync(dir)
    for (const [name, bytes] of Object.entries(grid(stage))) {
      writeFileSync(join(dir, name), bytes, { flag: 'wx' })
    }
  }
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  try {
    if (process.argv.length !== 3 || !process.argv[2].trim()) {
      throw new Error('Usage: node assets/tests/grid.mjs <临时目录>')
    }
    writeGrids(process.argv[2])
  } catch (error) {
    console.error(error.code ?? error.message)
    process.exitCode = 1
  }
}
