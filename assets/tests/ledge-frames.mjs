import assert from 'node:assert/strict'
import { events } from '../../tools/builtin-events.mjs'
import { bindings } from '../../tools/native-pack.mjs'
import { tile } from '../tools/png.mjs'
import { ends, physical, touch } from './qingya.mjs'

const names = new Map(events.filter(([code]) => code >= 1701 && code <= 1714).map(([code, key]) => [code, key]))
export const scenes = {
  side: [1701, 1702], balance: [1703], fish: [1704], nap: [1705], corner: [1706], jump: [1711, 1712, 1713, 1714]
}

// Assert PV_CAP_NONE and -7 through the C runner even when no clip starts.
// For live bindings, compare the actual pv_ledge_pair result with the
// manifest, including nonidentity cellMap and nonconsecutive reveal cells.
export function checkPairs(m, rows) {
  const { event } = bindings(m)
  const expected = []
  for (const [code, key] of names) {
    if (!Object.hasOwn(m.events, key)) continue
    const cells = event(key).frames.slice(0, 2).map(i => physical(m, i))
    assert.equal(new Set(cells).size, 2)
    expected.push(['pair', code, ...cells])
  }
  assert.deepEqual(rows.slice(0, expected.length), expected)
  return rows.slice(expected.length)
}

export function checkBeats(pack, rows, codes, left, cadence, builtin) {
  const { m, check } = pack
  const { event } = bindings(m)
  const display = ms => cadence === 60 ? Math.floor(Math.ceil(ms * 60 / 1000) * 1000 / 60) : ms
  const flip = Number(left !== (m.facing === 'left'))
  const starts = {
    1701: 1000, 1702: 2200, 1703: 1000, 1711: 1000, 1712: 1800,
    1713: display(1800 + 420), 1714: display(1800 + 420) + 490
  }
  if (builtin) Object.assign(starts, { 1704: 7400, 1705: 8200, 1706: display(7780) })
  const expected = []
  for (const code of codes) {
    const clip = event(names.get(code)), action = m.actions.indexOf(clip) + 1
    const start = starts[code] ?? rows[expected.length]?.[1]
    if (code >= 1704 && code <= 1706) assert(start >= 7000 && start <= 16000, clip.id)
    const at = display(start), offsets = ends(clip)
    const until = code === 1713 ? start + 490 : start + offsets.at(-1)
    expected.push(['start', at, code])
    // The preparation waits for a fresh VERIFY. Air holds its final drawing
    // until contact. Landing ages from physical contact, even between ticks.
    for (const [i, logical] of clip.frames.entries()) {
      const ms = display(start + (i ? offsets[i - 1] : 0))
      assert(ms < display(until))
      expected.push(['beat', ms - at, code, action, logical, physical(m, logical), flip, 0])
    }
    expected.push(['end', display(until), code])
  }
  assert.deepEqual(rows, expected, [m.displayName, codes, left, cadence].join(' '))
  for (const code of codes) {
    const clip = event(names.get(code))
    const beats = rows.filter(([tag, , n]) => tag === 'beat' && n === code)
    const images = beats.map(row => check(row, clip))
    assert.notEqual(images[0], images[1], clip.id)
  }
}

// Pick an opaque pixel in a real base-pose part. Inheriting that zone on
// any ledge frame would turn an ordinary pat into a different interaction.
function target(m, image, size, flip) {
  const base = bindings(m).event('pose.base'), zones = m.zones[base.zones]
  const opaque = (x, y) => {
    for (let j = Math.floor(y * m.cell / size); j * size < (y + 1) * m.cell; ++j) {
      for (let i = Math.floor(x * m.cell / size); i * size < (x + 1) * m.cell; ++i) {
        if (image.data[4 * (j * m.cell + i) + 3] !== 255) return false
      }
    }
    return true
  }
  for (let y = 0; y < size; ++y) for (let x = 0; x < size; ++x) {
    if (touch(zones, (x + .5) / size, (y + .5) / size) === 'touch.pat' || !opaque(x, y)) continue
    return [flip ? size - 1 - x : x, y]
  }
  assert.fail('没有可见的按下目标')
}

export function pressEachBeat({ m, atlas }, size, rows, replay) {
  const effect = m.reactions[m.events['touch.pat'].reaction]?.fx ?? 'none'
  for (const [i, [tag, , code, , logical, cell, flip]] of rows.entries()) {
    if (tag !== 'beat') continue
    const xy = target(m, tile(atlas, cell, m.cell), size, flip)
    const result = replay(code, logical, ...xy)
    const end = code === 1713 ? ['grab', code, cell] : ['pat', code, cell, ['none', 'heart', 'spark'].indexOf(effect)]
    assert.deepEqual(result, [...rows.slice(0, i), end], names.get(code) + ' 触摸格 ' + cell)
  }
}
