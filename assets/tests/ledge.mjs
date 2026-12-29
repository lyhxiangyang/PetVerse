import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { copyFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { bridge, keys, swatches } from './ledge-fixtures.mjs'
import { checkBeats, checkPairs, pressEachBeat, scenes } from './ledge-frames.mjs'
import { run, runner, scratch } from './author-helpers.mjs'
import { verified } from './scene-frames.mjs'
import { writeGrids } from './grid.mjs'

const sizes = [96, 104], directions = [false, true]

for (const name of ['starmoon', 'qingya']) {
  test(name + ' 真库双尺双向逐毫秒、next_ms 和 60 Hz 见证十段窗沿原画，逐拍按下并核对减弱', t => {
    const pack = verified(fileURLToPath(new URL('../' + name, import.meta.url)))
    const cwd = scratch(t), execute = runner(t, 'ledge', cwd)
    assert.deepEqual(execute(pack.bytes, 96, 'init', 0, 0, 0, 'builtin'), [])
    const python = process.platform === 'win32' ? 'python' : 'python3'
    const seed = fileURLToPath(new URL('./seed-ledge.py', import.meta.url))
    execFileSync(python, ['-IB', seed], { cwd, timeout: 15000 })
    for (const size of sizes) for (const left of directions) {
      const drawn = new Set()
      for (const [scene, codes] of Object.entries(scenes)) {
        function replay(cadence, reduced, ...press) {
          const source = scene === 'nap' ? 20 : scene === 'fish' ? 4 : 19
          copyFileSync(join(cwd, 'seed-' + source + '.sqlite3'), join(cwd, 'trial.sqlite3'))
          const rows = execute(pack.bytes, size, scene, cadence, Number(left), reduced, 'builtin', ...press)
          return checkPairs(pack.m, rows)
        }
        const exact = replay(1, 0)
        checkBeats(pack, exact, codes, left, 1, true)
        assert.deepEqual(replay(0, 0), exact, 'next_ms ' + scene)
        checkBeats(pack, replay(60, 0), codes, left, 60, true)
        assert.deepEqual(replay(0, 1), [], '减弱动效 ' + scene)
        pressEachBeat(pack, size, exact, (...press) => replay(0, 0, ...press))
        for (const [tag, , , , , cell] of exact) if (tag === 'beat') drawn.add(cell)
      }
      assert.equal(drawn.size, 27)
    }
  })
}

test('仅合成窗口下独立新角色可只演一项、跨窗省指向、双窄缺平衡按条件躲藏', t => {
  const root = scratch(t), execute = runner(t, 'ledge')
  const cases = [
    [keys, ['side', 'balance', 'corner', 'fish', 'jump']],
    [keys.slice(0, 2), ['side', 'balance']],
    [['ledge.balance'], ['balance']], [['ledge.fish'], ['fish']], [['ledge.nap'], ['nap']],
    [['corner.nest'], ['corner']], [bridge, ['jump']]
  ]
  for (const [index, [selected, trials]] of cases.entries()) {
    const dir = join(root, String(index))
    swatches(dir, selected)
    assert.deepEqual(run(['check', dir])[0].hints, [])
    const pack = verified(dir)
    for (const scene of trials) for (const size of sizes) for (const left of directions) {
      let codes = scenes[scene]
      if (scene === 'balance' && !selected.includes('ledge.balance')) codes = scenes.side
      if (scene === 'jump' && !selected.includes('cross.point')) codes = codes.slice(1)
      const rows = execute(pack.bytes, size, scene, 0, Number(left), 0, 'preview')
      checkBeats(pack, checkPairs(pack.m, rows), codes, left, 0, false)
    }
  }
})

test('两包只删十项直绑，保留原图、动作、上窗与低跳，不能再触发窗沿节目或手动跨窗', t => {
  const execute = runner(t, 'ledge')
  for (const name of ['starmoon', 'qingya']) {
    const { m } = verified(fileURLToPath(new URL('../' + name, import.meta.url)))
    for (const key of keys) delete m.events[key]
    for (const scene of Object.keys(scenes)) for (const size of sizes) {
      assert.deepEqual(execute(m, size, scene, 0, 1, 0, 'preview'), [], scene)
    }
  }
})

test('删组留下同名动作与同样原画、单格和原网格 A/B 均无隐式 17xx 能力', t => {
  const root = scratch(t), execute = runner(t, 'ledge')
  writeGrids(root)
  const removed = join(root, 'removed'), minimal = join(root, 'minimal')
  run(['new', minimal])
  const m = swatches(removed)
  for (const key of keys) {
    m.actions.find(a => a.id === m.events[key]).id = key
    delete m.events[key]
  }
  writeFileSync(join(removed, 'manifest.json'), JSON.stringify(m))
  assert.equal(run(['check', removed])[0].hints.length, 10)
  for (const dir of [join(root, 'a'), join(root, 'b'), minimal, removed]) {
    const { bytes } = verified(dir)
    for (const scene of Object.keys(scenes)) for (const size of sizes) {
      assert.deepEqual(execute(bytes, size, scene, 0, 0, 0, 'preview'), [], scene)
    }
  }
})
