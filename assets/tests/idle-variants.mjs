// Replays of the official SINGLE pack. A variant owns only its own cels,
// even if the other clip of that event is also callable via pv_perform.
import assert from 'node:assert/strict'
import { copyFileSync } from 'node:fs'
import { join } from 'node:path'
import { checkBuiltinEvents, events } from '../../tools/builtin-events.mjs'
import { bindings } from '../../tools/native-pack.mjs'
import { ends, physical } from './qingya.mjs'
import { different, tick } from './show-frames.mjs'

const play = events.filter(([code]) => [1202, 1204, 1207, 1208].includes(code))
const cycle = play.flatMap(([, , , codes]) => codes)

// Include the first recovery sample. A transition is never the first cel.
function performances(rows) {
  const runs = []
  for (let i = 1; i < rows.length; i++) {
    const [, start, code, action, , , flip] = rows[i]
    if (!play.some(([n]) => n === code)) continue
    const previous = rows[i - 1][2]
    let end = i + 1
    while (rows[end]?.[2] === code) end++
    assert.equal(rows[end]?.[2], 1000, '自然收势 ' + action)
    runs.push({ start, previous, code, action, flip, beats: rows.slice(i, end + 1) })
    i = end
  }
  return runs
}

// Compare absolute display times. A 60 Hz display presents the last change
// at a given tick, including when two deadlines round to that same tick.
function expected(m, tag, run, cadence, phase = 0) {
  const { start, previous, code, action, flip } = run
  const clip = m.actions[action - 1], stops = ends(clip)
  const rows = []
  function put(t, event, number, logical, flag = 0) {
    const ms = tick(start + t + phase, cadence) - phase
    if (rows.at(-1)?.[1] === ms) rows.pop()
    rows.push([tag, ms, event, number, logical, physical(m, logical), flip, flag])
  }
  let first = 0
  if (previous === 1002) {
    const { fps } = clip.autoJoin
    for (const [i, n] of [0, 3, 4, 5].entries()) put(Math.ceil(i * 1000 / fps), code, action, n, 0x800)
    first = Math.ceil(4000 / fps)
    assert(first < stops[0])
  } else assert([1000, 1001].includes(previous))
  for (const [i, n] of clip.frames.entries()) put(i ? stops[i - 1] : first, code, action, n)
  put(stops.at(-1), 1000, 1, 6)
  return rows
}

export function idleVariants({ art, cwd, replay }) {
  const { m, bytes, draw } = art
  checkBuiltinEvents(m)
  const { variants } = bindings(m)
  assert.deepEqual(cycle, [30, 27, 33, 67, 8, 32])
  for (const size of [96, 104]) {
    function verify(tag, seed, left) {
      const run = (cadence, phase = 0) => {
        copyFileSync(join(cwd, 'seed-' + seed + '.sqlite3'), join(cwd, 'trial.sqlite3'))
        return performances(replay(bytes, size, cadence, left, 0, tag, phase))
      }
      const wake = run(0)
      if (tag === 'standing') {
        assert.deepEqual(run(1), wake, '逐毫秒与 next_ms')
        assert.deepEqual(wake.map(r => [r.start, r.previous, r.action]), [[2750, 1002, seed === 12 ? 27 : 32]])
      } else {
        assert.equal(wake.length, tag === 'free' ? 13 : 10)
        assert.deepEqual(wake.map(r => r.action), wake.map((_, i) => cycle[(seed + 1 + i) % cycle.length]))
      }
      for (const show of wake) {
        const { action, code, flip, beats } = show
        const key = play.find(([n]) => n === code)[1]
        assert(variants(key).includes(m.actions[action - 1]), key + ' 动作号 ' + action)
        if (tag !== 'free') assert.equal(flip, left)
        assert.deepEqual(beats, expected(m, tag, show, 0), key + ' next_ms')
        const frames = beats.slice(0, -1).map(row => draw(row[5], size, flip).display)
        for (let j = 1; j < frames.length; j++) different(frames[j - 1], frames[j], key + ' ' + j)
      }
      // Shift the display clock only. The first four samples after STAND
      // are transition tiles and cannot stand in for either opening cel.
      const first = r => r.beats.find(row => !row[7])[5]
      const standing = tag === 'standing'
      const opening = seed === 12 ? 76 : 114
      if (standing) assert.equal(first(wake[0]), opening)
      for (let phase = 0; phase < (standing ? 50 : 1); phase++) {
        const refresh = run(60, phase)
        assert.equal(refresh.length, wake.length)
        const label = [tag, seed, size, left, '60 Hz', phase].join(' ')
        if (standing) assert.equal(first(refresh[0]), opening, label)
        for (const [i, show] of wake.entries()) {
          assert.deepEqual(refresh[i].beats, expected(m, tag, show, 60, phase), label)
        }
      }
      return wake
    }

    // Reopen and leave the entire synthetic desktop empty for six minutes.
    const wake = verify('free', 4, 0)
    for (const action of [27, 32]) {
      const actual = wake.filter(r => r.action === action)
      assert.deepEqual(new Set(actual.map(r => r.previous)), new Set([1000, 1001]))
      assert.deepEqual(new Set(actual.map(r => r.flip)), new Set([0, 1]))
    }
    for (const left of [0, 1]) {
      verify('placed', 4, left)
      for (const seed of [12, 16]) verify('standing', seed, left)
    }
  }
}
