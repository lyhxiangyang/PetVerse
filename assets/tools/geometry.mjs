// Plain swatches for the author templates and the native A/B replay inputs.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { encode, surface, tile } from './png.mjs'

const colors = ['ffae43', 'ef7090', '78bf47', 'ab82eb', 'ff7751', 'ffca31', '638fee', 'eb62c9', '34ca8d']

export function geometry({ cell, columns, rows }) {
  assert(cell === 128 && columns * rows <= colors.length)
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
  const sha256 = {}
  for (const [name, bytes] of Object.entries(files)) {
    sha256[name] = createHash('sha256').update(bytes).digest('hex')
  }
  return { files, sha256 }
}
