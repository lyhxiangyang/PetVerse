import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync, writeFileSync } from 'node:fs'
import { isDeepStrictEqual } from 'node:util'
import { encode } from './png.mjs'

const hash = bytes => createHash('sha256').update(bytes).digest('hex')

// Keep short arrays of numbers or booleans on one line, including a final LF.
export function formatManifest(manifest) {
  return JSON.stringify(manifest, null, 2).replace(/\[\n[^\[\]{}"]{1,500}\]/g,
    row => row.replace(/\s/g, '').replaceAll(',', ', ')) + '\n'
}

// The author owns pack identity and animation bindings. An art build can update only
// the two PNG digests and, for deduplicated art, the logical-to-physical map.
export function writeImages(dir, { atlas, portrait, cellMap }) {
  const path = new URL('manifest.json', dir)
  const manifest = JSON.parse(readFileSync(path, 'utf8'))
  const { cell, columns, rows } = manifest
  assert.deepEqual([atlas.width, atlas.height], [columns * cell, rows * cell])
  const png = encode(atlas, { filtered: true })
  const icon = encode(portrait)
  const sha256 = { 'atlas.png': hash(png), 'portrait.png': hash(icon) }
  const updated = { ...manifest, sha256 }
  if (cellMap) updated.cellMap = cellMap

  writeFileSync(new URL('atlas.png', dir), png)
  writeFileSync(new URL('portrait.png', dir), icon)
  if (!isDeepStrictEqual(manifest, updated)) writeFileSync(path, formatManifest(updated))
}
