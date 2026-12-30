import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readdirSync } from 'node:fs'
import { join } from 'node:path'
import { fileURLToPath } from 'node:url'
import { bindings, fields } from '../../tools/native-pack.mjs'
import { inspectImages, readRegular } from '../tools/pack-info.mjs'
import { formatManifest } from '../tools/write-images.mjs'
import { filenames } from './author-helpers.mjs'

export const directory = fileURLToPath(new URL('../qingya/', import.meta.url))
const identity = {
  schema: 7, packId: '75e07656-3743-44e9-9d76-f0a1153be1d3', version: '1.6.0',
  displayName: '晴芽', defaultName: '晴芽', cell: 256, baseline: 250,
  columns: 14, rows: 16, facing: 'right', hit: 'alpha'
}

export function readQingya() {
  assert.deepEqual(readdirSync(directory).sort(), filenames)
  const raw = readRegular(join(directory, 'manifest.json'), 1)
  const m = JSON.parse(raw)
  fields(m, identity, '晴芽 ')
  const { atlas, files, info } = inspectImages(directory, m.cell)
  fields(m, info, '晴芽 ')
  return { m, atlas, files: { ...files, 'manifest.json': raw }, ...bindings(m) }
}

// Check the five edits before reconstructing the exact 0.16 manifest for
// the older motion locks. This also guards every unrelated field and order.
export function beforeVariants(m) {
  const old = structuredClone(m)
  assert.equal(old.version, '1.6.0')
  old.version = '1.5.0'
  for (const [key, first, second, code, fps] of [
    ['idle.play', 'raindrop', 'canopy', 27, 50], ['idle.wave', 'wave', 'post', 32, 24]
  ]) {
    assert.deepEqual(old.events[key], [first, second])
    const clip = old.actions[code - 1]
    assert.equal(clip.id, second)
    assert.deepEqual(clip.autoJoin, { limit: 4, fps })
    delete clip.autoJoin
    old.events[key] = first
  }
  assert.equal(createHash('sha256').update(formatManifest(old)).digest('hex'),
    '72058adac3b9fb9ec58898401e3c838bed4b7b367de9d46cf685d89770137b50', '0.16 晴芽原清单')
  return old
}

export const physical = (m, i) => m.cellMap ? m.cellMap[i] : i
export function ends({ frames, fps, ms }) {
  let total = 0
  return frames.map((_, i) => ms ? (total += ms[i]) : Math.ceil((i + 1) * 1000 / fps))
}

// Use the first matching rectangle in artwork coordinates. Alpha is checked separately.
export function touch(zones, u, v) {
  const area = zones.find(({ rect: [l, t, r, b], closed = [true, true, false, false] }) =>
    (u > l || closed[0] && u === l) && (v > t || closed[1] && v === t) &&
    (u < r || closed[2] && u === r) && (v < b || closed[3] && v === b))
  return area ? 'touch.part.' + area.part : 'touch.pat'
}

export function alpha({ data, width }, u, v) {
  return data[4 * (Math.floor(v * width) * width + Math.floor(u * width)) + 3]
}
