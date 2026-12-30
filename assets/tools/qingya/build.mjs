import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { mkdirSync, writeFileSync } from 'node:fs'
import { pathToFileURL } from 'node:url'
import { copy, encode, surface } from '../png.mjs'
import { formatManifest } from '../write-images.mjs'
import { baseline, cell, readSheet } from '../cels.mjs'
import { sheets } from './cels.mjs'
import { motion as defaultMotion } from './motion.mjs'

const hash = bytes => createHash('sha256').update(bytes).digest('hex')

// Motion sees the source slots in reading order. Discarded slots stay null.
// Compact only frame references, never beat, gait or transition path indices.
function sequence(motion) {
  const frames = Object.create(null)
  let count = 0
  for (const { name, columns, rows, anchors } of sheets) {
    assert(!Object.hasOwn(frames, name), 'Duplicate sheet ' + name)
    assert.equal(anchors.length, columns * rows, name + ' slot count')
    frames[name] = Object.freeze(Array.from(anchors, anchor => {
      if (anchor === null) return null
      assert(Array.isArray(anchor) && [2, 4].includes(anchor.length), name + ' missing anchor')
      return count++
    }))
  }

  const script = motion(Object.freeze(frames))
  const used = new Set(script.transitions?.path)
  const ids = new Set()
  for (const clip of script.actions) {
    assert(clip.id && !ids.has(clip.id), 'Missing or duplicate action ' + clip.id)
    ids.add(clip.id)
    assert(Array.isArray(clip.frames) && clip.frames.length, clip.id + ' missing frames')
    for (const id of clip.frames) used.add(id)
    if (Object.hasOwn(clip, 'reduced')) used.add(clip.reduced)
  }
  const names = new Set()
  for (const { name } of script.manual ?? []) {
    assert(name && !names.has(name), 'Missing or duplicate performance ' + name)
    names.add(name)
  }
  for (const id of used) {
    assert(Number.isInteger(id) && id >= 0 && id < count, 'Missing or discarded frame ' + id)
  }
  const packed = new Map([...used].sort((a, b) => a - b).map((id, index) => [id, index]))
  const indexOf = id => packed.get(id)
  const actions = script.actions.map(clip => {
    const action = { ...clip, frames: clip.frames.map(indexOf) }
    if (Object.hasOwn(clip, 'reduced')) action.reduced = indexOf(clip.reduced)
    return action
  })
  const bindings = { ...script, actions }
  if (script.transitions) {
    bindings.transitions = { ...script.transitions, path: script.transitions.path.map(indexOf) }
  }
  return { frames, packed, bindings }
}

// Count the transparent end of the last row against the decoded pixel budget.
export function layout(count) {
  assert(Number.isSafeInteger(count) && count > 0, 'Expected a nonempty frame set')
  // Extend the existing 14-column atlas by a row before moving any old
  // drawing to a different column. The transposed grid costs the same.
  const columns = count > 14 * 14 && count <= 14 * 15 ? 14 : Math.ceil(Math.sqrt(count))
  const rows = Math.ceil(count / columns)
  assert(columns * cell <= 8192 && rows * cell <= 8192 &&
    columns * rows * cell * cell <= 16_777_216, 'Atlas pixel budget')
  return { columns, rows }
}

function build({ source = new URL('../../qingya-source/', import.meta.url),
  motion = defaultMotion } = {}) {
  const { frames, packed, bindings } = sequence(motion)
  const { columns, rows } = layout(packed.size)
  const atlas = surface(columns * cell, rows * cell)
  const seen = new Map()
  let portrait
  for (const sheet of sheets) {
    const slots = frames[sheet.name]
    if (sheet.name !== 'home' && !slots.some(id => packed.has(id))) continue
    const art = readSheet(source, sheet)
    if (sheet.name === 'home') portrait = art.portrait()
    for (const [i, id] of slots.entries()) {
      if (!packed.has(id)) continue
      const frame = art.frame(i)
      const key = hash(frame.data), name = sheet.name + '[' + i + ']'
      assert(!seen.has(key), name + ' duplicates ' + seen.get(key))
      seen.set(key, name)
      const n = packed.get(id)
      copy(atlas, frame, n % columns * cell, Math.floor(n / columns) * cell)
    }
  }
  assert.equal(seen.size, packed.size)
  assert(portrait, 'Missing portrait source')
  const png = encode(atlas, { filtered: true }), icon = encode(portrait)
  const manifest = {
    schema: 6, packId: '75e07656-3743-44e9-9d76-f0a1153be1d3', version: '1.3.0',
    displayName: '晴芽', defaultName: '晴芽', cell, columns, rows, baseline,
    facing: 'right', hit: 'alpha',
    sha256: { 'atlas.png': hash(png), 'portrait.png': hash(icon) }
  }
  for (const key of Object.keys(bindings)) assert(!Object.hasOwn(manifest, key), 'Reserved field ' + key)
  Object.assign(manifest, bindings)
  return { rendered: { atlas, portrait, manifest }, png, icon }
}

// The normal build uses the local artwork and motion table. A partial sheet
// can be measured in memory with render({ source: directoryURL, motion }).
export function render(options = {}) {
  return build(options).rendered
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  const { rendered, png, icon } = build()
  const dir = new URL('../../qingya/', import.meta.url)
  mkdirSync(dir, { recursive: true })
  writeFileSync(new URL('atlas.png', dir), png)
  writeFileSync(new URL('portrait.png', dir), icon)
  writeFileSync(new URL('manifest.json', dir), formatManifest(rendered.manifest))
}
