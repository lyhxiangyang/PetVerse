// The core chooses the actual event, action, physical cell, mirror and
// wake-up. Independently verify the displayed pixels and the time line.
import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { copyFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { bindings } from '../../tools/native-pack.mjs'
import { run, runner, scratch } from './author-helpers.mjs'
import { boat, withoutBubbles } from './bubble-fixture.mjs'
import { writeGrids } from './grid.mjs'
import { alpha, ends, physical } from './qingya.mjs'
import { checkShow, different, loadArt } from './show-frames.mjs'

const sizes = [96, 104], flips = [0, 1]
const outcomes = [[1901, 'lift'], [1902, 'pop']]
const builtins = ['pack', 7, 1, 1, 1, 1, 1]

function replay(art, rows, size, flip, reduced, cadence, header) {
  assert.deepEqual(rows.shift(), header)
  const { m, draw } = art
  const { event } = bindings(m)
  let previous
  for (const [code, tag] of outcomes) {
    const clip = event('bubble.' + tag)
    const stops = ends(clip)
    assert.deepEqual(rows.shift(), ['wake', reduced ? stops.at(-1) : stops[0]], tag)
    const first = rows[0][5]
    checkShow(art, rows, tag, code, clip, size, flip, reduced, cadence)
    const { display } = draw(first, size, flip)
    if (previous) {
      different(previous, display, '两个结局')
      different(previous, draw(first, size, !flip).display, '两个结局反向')
    }
    previous = display
  }
  assert.deepEqual(rows, [])
}

function presses(art, rows, size, flip, reduced) {
  assert.deepEqual(rows.shift(), builtins)
  const { m, draw } = art
  for (const [code, tag] of outcomes) {
    const clip = bindings(m).event('bubble.' + tag)
    const n = physical(m, reduced ? clip.reduced : clip.frames[0])
    const { frame, display } = draw(n, size, flip)
    assert(alpha(frame, .5, .5) >= 128 && alpha(display, .5, .5) >= 128)
    for (const closeFirst of [0, 1]) assert.deepEqual(rows.shift(), ['pat', code, n, flip, closeFirst])
  }
  assert.deepEqual(rows, [])
}

for (const name of ['starmoon', 'qingya']) {
  test(name + ' 固定种子经真库送风与自破，逐毫秒、next_ms 和 60 Hz 核对双向双尺寸及减弱', t => {
    const art = loadArt(fileURLToPath(new URL('../' + name, import.meta.url)))
    const { bytes, m } = art
    const cwd = scratch(t), execute = runner(t, 'bubble', cwd)
    assert.deepEqual(execute(bytes, 96, 'init', 0, 1, 0), [])
    const python = process.platform === 'win32' ? 'python' : 'python3'
    execFileSync(python, ['-IB', fileURLToPath(new URL('./seed-ledge.py', import.meta.url))], { cwd, timeout: 15000 })
    for (const size of sizes) for (const flip of flips) for (const reduced of [0, 1]) {
      const sign = flip ? -1 : 1
      for (const cadence of [1, 0, 60]) {
        copyFileSync(join(cwd, 'seed-19.sqlite3'), join(cwd, 'trial.sqlite3'))
        const rows = execute(bytes, size, 'seed', cadence, sign, reduced)
        replay(art, rows, size, flip, reduced, cadence, builtins)
      }
      presses(art, execute(bytes, size, 'interrupt', 0, sign, reduced), size, flip, reduced)
    }
    // Same UUID, images and clip IDs, but no group. Keep the other games.
    for (const size of sizes) assert.deepEqual(execute(withoutBubbles(m), size, 'absent', 0, 1, 0),
      [['pack', 7, 0, 0, 0, 1, 1]])
  })
}

test('仅泡泡的朝左纸舟不要求跨窗、鼓面或部位，逻辑别名与独立减弱格按原画翻转一次', t => {
  const cwd = scratch(t), dir = join(cwd, '纸舟')
  boat(dir)
  const art = loadArt(dir)
  const execute = runner(t, 'bubble', cwd)
  for (const size of sizes) for (const flip of flips) for (const reduced of [0, 1]) {
    const rows = execute(art.bytes, size, 'preview', 0, flip ? 1 : -1, reduced)
    replay(art, rows, size, flip, reduced, 0, ['pack', 7, 0, 1, 1, 0, 0])
  }
})

test('A/B 原网格、单格和两种 schema 同名未绑动作都没有泡泡资格', t => {
  const cwd = scratch(t), root = scratch(t), execute = runner(t, 'bubble', cwd)
  writeGrids(root)
  run(['new', join(root, 'single')])
  const absent = withoutBubbles(boat(join(root, 'boat')))
  absent.actions[0].id = 'bubble.pop'
  absent.actions[2].id = 'bubble.lift'
  const inputs = ['a', 'b', 'single'].map(name => loadArt(join(root, name)).bytes)
  for (const source of [...inputs, absent, { ...absent, schema: 6 }]) {
    const { schema } = Buffer.isBuffer(source) ? JSON.parse(source) : source
    for (const size of sizes) assert.deepEqual(execute(source, size, 'absent', 0, 1, 0),
      [['pack', schema, 0, 0, 0, 0, 0]])
  }
})
