import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { join } from 'node:path'
import { inspectImages } from '../tools/pack-info.mjs'
import { tile } from '../tools/png.mjs'
import { bindings } from '../../tools/native-pack.mjs'
import { ends, physical } from './qingya.mjs'

const names = {
  1006: 'air.fall', 1007: 'air.rise', 1010: 'edge.peek', 1011: 'edge.climb', 1012: 'edge.hang',
  1102: 'drag.unhook', 1105: 'place.side', 1106: 'place.top', 1107: 'throw.up', 1108: 'throw.level',
  1109: 'throw.down', 1112: 'air.wall_up', 1113: 'air.wall_down', 1114: 'edge.hang_drop',
  1117: 'land.catch_ledge', 1118: 'land.climb', 1123: 'ledge.lost', 1124: 'ledge.blocked', 1126: 'travel.turn',
  1601: 'roam.fly.ready', 1602: 'roam.fly.up', 1603: 'roam.fly.down',
  1604: 'roam.hop.ready', 1605: 'roam.hop.up', 1606: 'roam.hop.down'
}

export function verified(dir) {
  const bytes = readFileSync(join(dir, 'manifest.json')), m = JSON.parse(bytes)
  const { atlas, info } = inspectImages(dir, m.cell)
  assert.deepEqual(info, { cell: m.cell, columns: m.columns, rows: m.rows, sha256: m.sha256 })
  return { m, bytes, atlas, check: atlasCheck(m, atlas) }
}

// Crop the returned physical tile from THIS atlas. A different clip index,
// a join, or two logical aliases for the same image are not a visible pair.
export function atlasCheck(m, atlas) {
  const { event } = bindings(m)
  const hashes = new Map()
  return ([, , code, action, logical, n, flip, join], clip = event(names[code])) => {
    assert.equal(m.actions[action - 1], clip, names[code])
    assert.equal(physical(m, logical), n, clip.id)
    assert([0, 1].includes(flip))
    if (join) {
      assert.equal(join, 0x800)
      assert(m.transitions.path.includes(logical))
      return
    }
    assert(clip.frames.includes(logical), clip.id + ' ' + logical)
    if (!hashes.has(n)) {
      const { data } = tile(atlas, n, m.cell)
      assert(data.some((v, i) => i % 4 === 3 && v >= 128), clip.id)
      hashes.set(n, createHash('sha256').update(data).digest('hex'))
    }
    return hashes.get(n)
  }
}

function pairs(rows, check, cases) {
  for (const [scene, codes] of Object.entries(cases)) {
    for (const code of codes) {
      const visible = rows.filter(([name, , event, , , , , join]) => name === scene && event === code && !join)
      assert(new Set(visible.map(row => check(row))).size >= 2, scene + ' ' + code)
    }
  }
}

// The 60 Hz host sees a change on the first display tick after its deadline.
// When two changes share that tick, only the final pose can have visible time.
function at60(rows, durations) {
  const sampled = []
  for (const [scene, ms, ...frame] of rows) {
    const base = scene === 'roam' && ms >= 620 ? 620 : 0
    const next = base + Math.floor(Math.ceil((ms - base) * 60 / 1000) * 1000 / 60)
    const last = sampled.at(-1)
    if (scene === 'roam' && ms === durations.roam) sampled.push([scene, ms, ...frame])
    else if (next < durations[scene]) {
      if (last?.[0] === scene && last[1] === next) sampled.pop()
      sampled.push([scene, next, ...frame])
    }
  }
  return sampled
}

function verifyClocks(run, check, cases, duration, compare = rows => rows) {
  const exact = run(1)
  const wake = run(0)
  const refresh = run(60)
  for (const rows of [exact, wake, refresh]) {
    for (const row of rows) check(row)
    pairs(rows, check, cases)
  }
  assert.deepEqual(compare(wake), compare(exact), 'next_ms 跨过可见变化')
  assert.deepEqual(compare(refresh), compare(at60(exact, duration)), '60 Hz 可见节拍')
  return exact
}

export function contacts(run, check, size, sign) {
  const exact = verifyClocks(run, check, {
    side: [1105, 1010, 1011, 1118], top: [1106, 1012, 1114], wall_up: [1112], wall_down: [1113],
    unhook: [1102], rise: [1107, 1007], level: [1108], down: [1109], fall: [1006],
    lost: [1123], blocked: [1124], turn: [1126]
  }, {
    side: 5370, top: 4167, wall_up: 530, wall_down: 350, unhook: 170, rise: size === 96 ? 320 : 309,
    level: 80, down: 80, fall: 347, lost: 167, blocked: 167, turn: 80
  })
  const times = (scene, code) => exact.filter(row => row[0] === scene && row[2] === code).map(row => row[1])
  assert.deepEqual(times('rise', 1107), [0, 32])
  assert.deepEqual(times('rise', 1007), [64, 120])
  for (const [name, code] of [['level', 1108], ['down', 1109], ['lost', 1123], ['blocked', 1124], ['turn', 1126]]) {
    assert.deepEqual(times(name, code), [0, 40])
  }
  assert.equal(times('wall_up', 1112)[0], size === 96 ? 253 : 242)
  assert.equal(times('wall_down', 1113)[0], size === 96 ? 79 : 75)
  assert.deepEqual(times('top', 1114), [4000, 4040])
  assert.equal(times('top', 1012)[0], 125)
  assert.equal(times('side', 1010)[0], 125)
  assert.deepEqual(times('side', 1011).slice(0, 8), [2000, 2200, 2274, 2347, 2420, 2475, 2544, 2612])
  assert.deepEqual(times('side', 1118), [5020, 5090, 5145, 5203, 5245, 5287, 5328])
  const grips = exact.filter(row => row[0] === 'side' && row[2] === 1011).map(row => row[4])
  assert.equal(grips.length, 40)
  assert.deepEqual(grips, Array(5).fill(grips.slice(0, 8)).flat())
  assert.equal(new Set(grips).size, 8)
  for (const [scene, ms, code, , , , flip, join] of exact) {
    if (scene === 'side' || scene === 'top' || [1112, 1113, 1011].includes(code)) {
      assert.equal(flip, Number(sign > 0), scene + ' ' + ms)
    }
    assert.equal(!!join, scene === 'side' && ms >= 5203)
  }
}

export function flight(m, run, check, kind) {
  const hop = kind === 'hop', ready = hop ? 1604 : 1601
  const peak = 620 + (hop ? 245 : 640), end = 620 + (hop ? 387 : 814)
  // Each preview chooses its own initial life seed. The C side checks the
  // flip against the actual displacement for this particular flight.
  function timing(rows) {
    assert.equal(new Set(rows.map(row => row[6])).size, 1)
    return rows.map(([tag, ms, code, action, logical, n, , join]) => [tag, ms, code, action, logical, n, join])
  }
  const exact = verifyClocks(run, check, { roam: [ready, ready + 1, ready + 2] }, { roam: end }, timing)
  const expected = []
  const { event } = bindings(m)
  for (const [code, start, stop] of [[ready, 0, 620], [ready + 1, 620, peak], [ready + 2, peak, end], [1117, end, end + 1]]) {
    const clip = event(names[code]), offsets = ends(clip)
    for (let t = start; t < stop; t += offsets.at(-1)) {
      for (const [i, logical] of clip.frames.entries()) {
        const ms = t + (i ? offsets[i - 1] : 0)
        if (ms < stop) expected.push([ms, code, logical])
      }
      if (!clip.loop) break
    }
  }
  assert.deepEqual(exact.map(([, ms, code, , logical]) => [ms, code, logical]), expected)
}
