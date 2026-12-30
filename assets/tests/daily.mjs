// Unscripted idle, movement and chat alongside the specialist replays.
// Count consecutive visible poses in one occurrence, never a transition
// or two repeats of the same static image.
import assert from 'node:assert/strict'
import { copyFileSync, unlinkSync } from 'node:fs'
import { join } from 'node:path'
import { events } from '../../tools/builtin-events.mjs'
import { bindings } from '../../tools/native-pack.mjs'
import { physical } from './qingya.mjs'

const keys = new Map(events)
const expected = {
  idle: [1000, 1001, 1201, 1202, 1203, 1204, 1205, 1206, 1207, 1208, 1209],
  stand: [1002], hover: [1015], chat: [1127], reply: [1301, 1302, 1303],
  held: [1005], cancel: [1009], soft: [1121], apex: [1110], ceiling: [1111],
  hard: [1119], glide: [1008, 1120], throw: [1122], walk: [1003], run: [1004],
  adjust: [1125], lift: [1103]
}

function check({ m, draw }, rows, size, flip, cases) {
  const pending = new Set(Object.values(cases).flat())
  const { variants } = bindings(m)
  let previous
  for (const [tag, ms, code, action, logical, cell, dir, join] of rows) {
    assert(Object.hasOwn(cases, tag))
    assert.equal(physical(m, logical), cell)
    const clip = m.actions[action - 1]
    assert(variants(keys.get(code)).includes(clip), tag + ' ' + code + ' action ' + action)
    assert.equal(dir, flip)
    if (join) {
      assert.equal(join, 0x800)
      assert(m.transitions.path.includes(logical))
      previous = undefined
      continue
    }
    assert(clip.frames.includes(logical))
    if (pending.has(code) && cases[tag].includes(code) && previous?.tag === tag && previous.code === code &&
        previous.action === action && previous.ms < ms && previous.cell !== cell) {
      const frame = n => draw(n, size, dir).display.data
      assert(!frame(previous.cell).equals(frame(cell)), tag + ' ' + code)
      pending.delete(code)
    }
    previous = { tag, ms, code, action, cell }
  }
  assert.deepEqual([...pending], [], '缺少连续两拍的实际画面')
}

export function daily(art, cwd, replay) {
  for (const size of [96, 104]) for (const cadence of [0, 60]) {
    // Entry has its own initial facing. No recovery/drag before landing.
    check(art, replay(art.bytes, size, cadence, 0, 0, 'entry', 0), size, 1, { entry: [1115] })
    unlinkSync(join(cwd, 'entry.sqlite3'))
    for (const flip of [0, 1]) {
      copyFileSync(join(cwd, 'seed-19.sqlite3'), join(cwd, 'trial.sqlite3'))
      check(art, replay(art.bytes, size, cadence, flip, 0, 'daily', 0), size, flip, expected)
    }
  }
}
