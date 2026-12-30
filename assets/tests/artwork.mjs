import assert from 'node:assert/strict'
import { bindings, ledgeKeys, starId } from '../../tools/native-pack.mjs'
import { checkBuiltinEvents } from '../../tools/builtin-events.mjs'
import { alpha, ends, physical } from './qingya.mjs'

// Largest common solid square ending at each pixel, in display coordinates.
// Include the reduced frame. A different draggable patch on every beat is insufficient.
export function dragSquare(images, size, side, threshold) {
  const squares = new Uint16Array(size * size)
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    if (!images.every(frame => alpha(frame, (x + .5) / size, (y + .5) / size) >= threshold)) continue
    const i = y * size + x
    squares[i] = x && y ? 1 + Math.min(squares[i - 1], squares[i - size], squares[i - size - 1]) : 1
    if (squares[i] >= side) return true
  }
  return false
}

// Test the same pixel centres used for a local alpha hit. Compare visible RGB
// on both backdrops, so a hidden channel or a one-pixel fringe can't fake a pose.
function appearance(frame, size) {
  const dark = Buffer.alloc(size * size * 3), light = Buffer.alloc(dark.length, 255)
  let hits = 0
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const sx = Math.floor((x + .5) * frame.width / size), sy = Math.floor((y + .5) * frame.width / size)
    const p = (sy * frame.width + sx) * 4, a = frame.data[p + 3]
    if (a < 128) continue
    hits++
    for (let c = 0; c < 3; c++) {
      const dst = (y * size + x) * 3 + c
      dark[dst] = Math.round(frame.data[p + c] * a / 255)
      light[dst] = dark[dst] + 255 - a
    }
  }
  assert(hits > size * size / 8 && hits < size * size)
  return [dark, light]
}

// Require a patch of visible change, not a different file or a low RGB bit.
function different(a, b, mirrorSize = 0) {
  let changed = 0
  for (let p = 0; p < a.length; p += 3) {
    const q = mirrorSize ? p + 3 * (mirrorSize - 1 - 2 * (p / 3 % mirrorSize)) : p
    const delta = Math.max(Math.abs(a[p] - b[q]), Math.abs(a[p + 1] - b[q + 1]), Math.abs(a[p + 2] - b[q + 2]))
    if (delta >= 16 && ++changed >= 12) return true
  }
  return false
}

export function checkArtwork(m, image) {
  checkBuiltinEvents(m)
  const { event, variants, manual, autonomy } = bindings(m)
  const keys = Object.keys(m.events)
  const parts = keys.filter(key => key.startsWith('touch.part.'))
  assert.equal(parts.length, 4)
  assert.equal(new Set([...parts, 'touch.pat'].map(event)).size, 5)
  assert.equal(autonomy.length, m.packId === starId ? 9 : 11)
  assert.deepEqual(new Set([...keys.flatMap(variants), ...manual]), new Set(m.actions))
  const multi = new Set(keys.filter(key => Array.isArray(m.events[key])).flatMap(variants))
  for (const key of ledgeKeys) {
    const a = event(key)
    const images = [...new Set([...a.frames, a.reduced])].map(image)
    for (const [size, side] of [[96, 22], [104, 24], [256, 60]]) {
      assert(dragSquare(images, size, side, 255), key + ' 拖区 ' + size)
    }
  }
  for (const kind of ['fly', 'hop']) {
    const key = 'roam.' + kind
    const ready = event(key + '.ready'), down = event(key + '.down')
    assert.equal(ends(ready).at(-1), 620)
    assert.notEqual(physical(m, down.frames[0]), physical(m, down.frames[1]), key)
    for (const phase of ['ready', 'up', 'down']) {
      const action = event(key + '.' + phase)
      assert.equal(action.mirror ?? 'follow', 'follow', action.id)
      assert(!action.zones && !action.autoJoin && !action.manualJoin, action.id)
    }
  }
  for (const size of [96, 104, 256]) {
    const seen = new Map()
    for (const a of m.actions) {
      assert(Number.isInteger(a.reduced), a.id)
      const indices = [...new Set(a.frames)]
      for (const i of [...indices, a.reduced]) {
        const n = physical(m, i)
        if (!seen.has(n)) seen.set(n, appearance(image(i), size))
      }
      for (const backdrop of [0, 1]) {
        const visible = indices.map(i => seen.get(physical(m, i))[backdrop])
        assert(visible.some(frame => different(frame, visible[0])), [a.id, size, '缺少第二张可辨原画'].join(' '))
        if (multi.has(a)) {
          const beats = a.frames.map(i => seen.get(physical(m, i))[backdrop])
          for (let i = 1; i < beats.length; ++i) {
            assert(different(beats[i - 1], beats[i]), [a.id, size, backdrop, i, '相邻原格不可辨'].join(' '))
          }
        }
        if (ledgeKeys.includes(a.id) || a.id.startsWith('chain.') || a.id.startsWith('bubble.')) {
          const [first, second] = a.frames.map(i => seen.get(physical(m, i))[backdrop])
          assert(different(first, second) && different(first, second, size),
            [a.id, size, backdrop, '首两拍相同、仅镜像或变化不足'].join(' '))
        }
      }
    }
  }
}
