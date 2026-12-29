import assert from 'node:assert/strict'
import { existsSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { run, runner, scratch } from './author-helpers.mjs'
import { paper, withoutChains } from './chain-fixture.mjs'
import { writeGrids } from './grid.mjs'
import { ends, physical } from './qingya.mjs'
import { checkShow, loadArt, tick, verifyPress } from './show-frames.mjs'

const parts = {
  wing: [65 / 256, 156 / 256], paw: [95 / 256, 223 / 256],
  umbrella: [75 / 256, 184 / 256], sprout: [128.5 / 256, 80.5 / 256], boots: [127.5 / 256, 227.5 / 256],
  ear: [.31, .3], bell: [.7, .3], heel: [.25, .7], face: [.43, .42]
}
const otherPaw = [162.5 / 256, 221.5 / 256]
const marks = ['none', 'feather', 'star', 'drop', 'ripple', 'ring']
const sizes = [96, 104], flips = [0, 1]

function press(art, execute, options) {
  const { m, bytes } = art
  const { size, flip, mode = 0, cadence = 0, scenario = 'complete', delay = 250, hold = 0,
    from, source = parts[from], bundled = false } = options
  const rule = m.chains?.find(r => r.from === from)
  const to = scenario === 'wrong' ? from : rule?.to
  const target = options.target ?? (scenario === 'wrong' ? source : rule?.at ?? source)
  const x = u => flip ? 1 - u : u
  const sign = Boolean(flip) === (m.facing === 'left') ? 1 : -1
  const rows = execute(bytes, size, cadence, scenario, mode, sign,
    x(source[0]), source[1], x(target[0]), target[1], delay, hold)
  const enabled = key => Number(Object.hasOwn(m.events, key))
  assert.deepEqual(rows.shift(), ['pack', m.schema, Number(bundled), enabled('chain.pair'), enabled('chain.repeat')])
  if (scenario === 'bare') return assert.deepEqual(rows, [])

  const action = id => m.actions.find(a => a.id === id)
  const binding = part => m.events['touch.part.' + part]
  const reaction = part => m.reactions?.[binding(part).reaction]
  const fx = part => ['none', 'heart', 'spark'].indexOf(reaction(part)?.fx ?? 'none')
  const response = part => action(reaction(part)?.clip ?? binding(part))
  const base = action(m.events['pose.base'])
  const group = Object.keys(m.zones).sort().indexOf(base.zones) + 1
  function drawn(row, point, part) {
    const [, logical, n, left] = row
    assert.equal(n, physical(m, logical))
    assert.equal(left, flip)
    if (mode) assert.equal(logical, base.reduced ?? base.frames[0])
    else assert(base.frames.includes(logical))
    verifyPress(art, n, size, left, point, part)
  }
  const start = rows.shift()
  assert.equal(start[0], 'source')
  assert.equal(start[4], group)
  drawn(start, source, from)
  assert.deepEqual(rows.shift(), ['fx', fx(from)])
  const first = response(from)
  checkShow(art, rows, 'first', 1014, first, size, flip, mode & 1, cadence)
  if (scenario === 'disabled' || scenario === 'absent') return assert.deepEqual(rows, [])

  const event = rule.to === from ? 1802 : 1801
  const ready = ends(first).at(-1) + (!mode && from === 'paw' ? 125 : 0)
  const at = tick(ready, cadence)
  const [, , , logical, n] = rows[0]
  assert.deepEqual(rows.shift(), ['ready', at, 250 - (at - ready), logical, n, flip, marks.indexOf(rule.mark),
    event, x(rule.at[0]), rule.at[1]])
  drawn(['base', logical, n, flip], rule.at, rule.to)
  const second = rows.shift()
  assert.equal(second[0], 'target')
  assert.equal(second[4], group)
  drawn(second, target, to)
  if (scenario !== 'cancel') {
    assert.deepEqual(rows.shift(), ['fx', fx(to)])
    if (delay < 6000 && scenario === 'complete') {
      const clip = action(m.events[event === 1801 ? 'chain.pair' : 'chain.repeat'])
      checkShow(art, rows, 'finish', event, clip, size, flip, mode & 1, cadence)
    } else assert.deepEqual(rows.shift(), ['ordinary', m.actions.indexOf(response(to)) + 1])
  }
  assert.deepEqual(rows, [])
}

for (const name of ['starmoon', 'qingya']) {
  test(name + ' 真实点按、自然回位、模拟呈现、再按与专属收尾，双向核对 96/104 的原色和实绘像素', t => {
    const art = loadArt(fileURLToPath(new URL('../' + name, import.meta.url)))
    const { m } = art
    const cwd = scratch(t), execute = runner(t, 'chain', cwd)
    const base = m.actions.find(a => a.id === m.events['pose.base'])
    const stills = new Set([...base.frames, base.reduced])
    for (const { from, to, at } of m.chains) for (const size of sizes) for (const flip of flips) {
      const options = { from, size, flip, bundled: true }
      const replay = extra => press(art, execute, { ...options, ...extra })
      assert(Math.min(...at, 1 - at[0], 1 - at[1]) * size >= 10)
      for (const scale of [1, 1.25, 1.5, 1.75, 2]) for (const i of stills) {
        verifyPress(art, physical(m, i), size * scale, flip, at, to, 4)
      }
      for (const cadence of [1, 0, 60]) {
        replay({ cadence, delay: 5999, hold: 501 })
        replay({ cadence, mode: 1 })
      }
      replay({ mode: 2, delay: 0 })
      if (to === 'paw') replay({ target: otherPaw, source: from === 'wing' ? [191 / 256, 153 / 256] : otherPaw })
      replay({ delay: 6000 })
      // Autonomy can already select a new, zoneless pose at 6001.
      // Pause it before starting so the late press is still on the same part.
      replay({ mode: 2, delay: 6001 })
      for (const scenario of ['cancel', 'reset', 'dismiss', 'disabled']) replay({ scenario })
      if (from !== to) replay({ scenario: 'wrong' })
    }
    // Re-serializing the manifest keeps the same UUID and all explicit
    // capabilities in PREVIEW. Only the exact original may open a profile.
    const extension = { ...art, bytes: m }
    for (const { from } of m.chains) press(extension, execute, { from, size: 104, flip: 1 })
    const plain = withoutChains(m)
    for (const { from } of m.chains) press({ ...art, m: plain, bytes: plain }, execute,
      { from, size: 96, flip: 0, scenario: 'absent' })
    assert(!existsSync(join(cwd, 'denied.sqlite3')))
  })
}

test('朝左原画只镜像一次，同动作异名部位、同名双区、闭边界和命名特效按票提交', t => {
  const cwd = scratch(t), dir = join(cwd, '纸')
  paper(dir)
  const art = loadArt(dir)
  const execute = runner(t, 'chain', cwd)
  for (const { from } of art.m.chains) for (const size of sizes) for (const flip of flips) {
    const options = { from, size, flip }
    for (const mode of [0, 1, 2]) press(art, execute, { ...options, mode })
    if (from !== 'bell') press(art, execute, { ...options, target: [.61, .71] })
  }
  const m = structuredClone(art.m)
  delete m.events['chain.pair']
  m.chains = m.chains.slice(-1)
  for (const from of ['ear', 'bell', 'heel']) {
    press({ ...art, m, bytes: m }, execute, { from, size: 104, flip: 1, scenario: from === 'heel' ? 'complete' : 'absent' })
  }
  assert(!existsSync(join(cwd, 'denied.sqlite3')))
})

test('原网格 A/B 和单格无部位角色启用后仍无配对资格，预览不可获得存档权限', t => {
  const cwd = scratch(t), root = scratch(t)
  const execute = runner(t, 'chain', cwd)
  writeGrids(root)
  run(['new', join(root, 'bare')])
  for (const stage of ['a', 'b', 'bare']) {
    const art = loadArt(join(root, stage))
    for (const size of sizes) for (const flip of flips) {
      press(art, execute, { from: 'face', size, flip, scenario: stage === 'bare' ? 'bare' : 'absent' })
    }
  }
  assert(!existsSync(join(cwd, 'denied.sqlite3')))
})
