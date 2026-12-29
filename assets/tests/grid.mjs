// Temporary input for the native pack replays. Only the JSON is checked in.
import { lstatSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs'
import { join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { geometry } from '../tools/geometry.mjs'

function grid(stage) {
  const source = new URL('./fixtures/grid-' + stage + '.json', import.meta.url)
  const manifest = JSON.parse(readFileSync(source, 'utf8'))
  const { files, sha256 } = geometry(manifest)
  files['manifest.json'] = JSON.stringify({ ...manifest, sha256 }, null, 2) + '\n'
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
