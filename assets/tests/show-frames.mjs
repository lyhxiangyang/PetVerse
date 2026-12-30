// Independent offscreen host. Filter premultiplied RGBA from the indicated
// physical tile, flipping *before* sampling. Check source alpha separately.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { join } from 'node:path'
import { inspectImages } from '../tools/pack-info.mjs'
import { tile } from '../tools/png.mjs'
import { alpha, ends, physical } from './qingya.mjs'

function draw(frame, size, flip) {
  const { data, width } = frame
  const spans = Array.from({ length: size }, (_, n) => {
    const low = n * width, high = low + width, weights = []
    for (let i = Math.floor(low / size); i * size < high; ++i) {
      weights.push([i, Math.min(high, (i + 1) * size) - Math.max(low, i * size)])
    }
    return weights
  })
  const out = Buffer.alloc(size * size * 4)
  const avg = v => Math.round(v / (width * width))
  let solid = 0
  for (let y = 0, p = 0; y < size; y++) for (let x = 0; x < size; x++, p += 4) {
    let a = 0, r = 0, g = 0, b = 0
    for (const [j, h] of spans[y]) for (const [i, w] of spans[x]) {
      const q = (j * width + (flip ? width - 1 - i : i)) * 4, opacity = data[q + 3]
      a += opacity * h * w
      r += Math.round(data[q] * opacity / 255) * h * w
      g += Math.round(data[q + 1] * opacity / 255) * h * w
      b += Math.round(data[q + 2] * opacity / 255) * h * w
    }
    if (avg(a) < 8) continue
    out[p] = avg(r)
    out[p + 1] = avg(g)
    out[p + 2] = avg(b)
    out[p + 3] = avg(a)
    if (out[p + 3] >= 128) solid++
  }
  assert(solid > size * size / 8 && solid < size * size)
  assert(!out[3] && !out.at(-1))
  return { width: size, data: out }
}

export function loadArt(dir) {
  const bytes = readFileSync(join(dir, 'manifest.json')), m = JSON.parse(bytes)
  const { atlas, info } = inspectImages(dir, m.cell)
  assert.deepEqual(info, { cell: m.cell, columns: m.columns, rows: m.rows, sha256: m.sha256 })
  return { bytes, m, draw: artwork(m, atlas) }
}

function artwork(m, atlas) {
  const cache = new Map()
  return (n, size, flip) => {
    const key = n + '/' + size
    if (!cache.has(key)) {
      const frame = tile(atlas, n, m.cell)
      const images = [draw(frame, size, false), draw(frame, size, true)]
      const [a, b] = images.map(image => image.data)
      for (let i = 0; i < size * size; ++i) {
        const j = i + size - 1 - 2 * (i % size)
        assert.equal(a.readUInt32LE(i * 4), b.readUInt32LE(j * 4), '镜像 RGBA ' + key)
      }
      cache.set(key, images.map(display => ({ frame, display })))
    }
    return cache.get(key)[Number(flip)]
  }
}

// Reflected bounds retain their own edge flags. Do not re-reflect the
// query, which would round e.g. the synthetic right edge out of the zone.
function partAt(zones, x, y, flip) {
  for (const { part, rect, closed = [true, true, false, false] } of zones) {
    let [l, t, r, b] = rect
    let [lc, tc, rc, bc] = closed
    if (flip) {
      ;[l, r] = [1 - r, 1 - l]
      ;[lc, rc] = [rc, lc]
    }
    if ((l < x || lc && x === l) && (r > x || rc && x === r) &&
        (t < y || tc && y === t) && (b > y || bc && y === b)) return part
  }
}

export function verifyPress({ m, draw }, n, size, flip, [u, v], part, radius = 0) {
  const base = m.actions.find(a => a.id === m.events['pose.base'])
  const zones = m.zones[base.zones]
  const { frame, display } = draw(n, size, flip)
  const raw = x => flip ? 1 - x : x
  const x = raw(u)
  assert.equal(partAt(zones, x, v, flip), part)
  assert(alpha(frame, u, v) >= 128)
  for (let i = -radius; i <= radius; i++) for (let j = -radius; j <= radius; j++) {
    const a = (Math.floor(x * size) + .5 + i) / size, b = (Math.floor(v * size) + .5 + j) / size
    assert.equal(partAt(zones, a, b, flip), part)
    assert.equal(alpha(frame, raw(a), b), 255)
    assert.equal(alpha(display, a, b), 255)
  }
}

export function different({ data: a }, { data: b }, label) {
  for (const light of [false, true]) {
    let changed = 0
    for (let i = 0; i < a.length; i += 4) {
      const bias = light ? b[i + 3] - a[i + 3] : 0
      for (let j = i; j < i + 3; ++j) if (Math.abs(a[j] - b[j] + bias) >= 16) {
        ++changed
        break
      }
    }
    assert(changed >= 12, label + ' 可见差异 ' + changed)
  }
}

export const tick = (ms, cadence) => cadence === 60 ? Math.floor(Math.ceil(ms * 60 / 1000) * 1000 / 60) : ms

export function checkShow({ m, draw }, rows, tag, code, clip, size, flip, reduced, cadence) {
  const stops = ends(clip)
  const frames = reduced ? [clip.reduced ?? clip.frames[0]] : clip.frames
  const seen = []
  for (const [i, logical] of frames.entries()) {
    if (i && logical === frames[i - 1]) continue
    const t = tick(i ? stops[i - 1] : 0, cadence)
    const n = physical(m, logical)
    assert.deepEqual(rows.shift(), [tag, t, code, m.actions.indexOf(clip) + 1, logical, n, flip, 0], clip.id)
    const { display } = draw(n, size, flip)
    if (seen.length === 1) {
      different(seen[0], display, clip.id)
      different(seen[0], draw(n, size, !flip).display, clip.id + ' 反向')
    }
    seen.push(display)
  }
  assert.equal(reduced ? seen.length === 1 : seen.length >= 2, true)
  assert.deepEqual(rows.shift(), ['end', code, tick(stops.at(-1), cadence)], clip.id)
}
