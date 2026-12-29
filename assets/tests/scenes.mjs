import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { readFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { bindings, speech } from '../../tools/native-pack.mjs'
import { inspectImages } from '../tools/pack-info.mjs'
import { tile } from '../tools/png.mjs'
import { buildReplay, scratch } from './author-helpers.mjs'
import { writeGrids } from './grid.mjs'
import { alpha, ends, physical, touch } from './qingya.mjs'
import { atlasCheck, contacts, flight } from './scene-frames.mjs'

const official = ['starmoon', 'qingya'].map(name => fileURLToPath(new URL('../' + name, import.meta.url)))
const points = [96, 104]
const raw = dir => readFileSync(join(dir, 'manifest.json'))

function runner(t, name) {
  const cwd = scratch(t)
  const { exe, env } = buildReplay(cwd, './' + name + '-replay.c')
  return (source, ...args) => {
    const input = Buffer.isBuffer(source) ? source : JSON.stringify(source)
    const output = execFileSync(exe, args.map(String), { cwd, env, input, timeout: 15000, encoding: 'utf8' })
    if (!output) return []
    return output.trim().split(/\r?\n/).map(line => {
      const [tag, ...values] = line.split(' ')
      return [tag, ...values.map(Number)]
    })
  }
}

function verified(dir) {
  const bytes = raw(dir), m = JSON.parse(bytes)
  const { atlas, info } = inspectImages(dir, m.cell)
  assert.deepEqual(info, { cell: m.cell, columns: m.columns, rows: m.rows, sha256: m.sha256 })
  return { m, bytes, atlas, check: atlasCheck(m, atlas) }
}

function invitations(m) {
  return speech().proactive.lines.map(({ id, invite }) => [
    String(Number(id.slice(1))), !invite ? 1 : m.events[invite.event] ? 2 : 0
  ]).sort((a, b) => Number(a[0]) - Number(b[0]))
}

test('真库逐项查询两包 88 项 DIRECT，删掉应答只过滤相应邀请，原格和相同 ID 不授予能力', t => {
  const run = runner(t, 'input')
  for (const dir of official) {
    const { bytes, m } = verified(dir)
    const keys = ['cozy', 'tidy', 'breeze', 'spark', 'look', 'tap', 'gaze', 'rest', 'surprise', 'hop', 'roll',
      'stretch'].map(k => 'answer.' + k)
    assert.deepEqual(new Set(Object.keys(m.events).filter(k => k.startsWith('answer.'))), new Set(keys))
    for (const size of points) {
      assert.deepEqual(run(bytes, size, 'bundled'), invitations(m))
      for (const [i, key] of keys.entries()) {
        const deleted = structuredClone(m)
        delete deleted.events[key]
        const expected = invitations(deleted)
        assert(expected.some(([, kind]) => !kind))
        assert.deepEqual(run(deleted, size, 'changed', 1401 + i), expected, key)
      }
    }
  }
})

// Pick an opaque, unambiguous point in actual artwork order. The real C
// press uses the displayed pixel centre, including the horizontal flip.
function targets({ m, atlas }, size) {
  const base = bindings(m).event('pose.base')
  const n = physical(m, base.frames[0]), frame = tile(atlas, n, m.cell)
  const zones = m.zones[base.zones]
  const keys = new Set(['touch.pat', ...zones.map(z => 'touch.part.' + z.part)])
  const selected = new Map()
  for (let y = 0; y < size && keys.size; ++y) for (let x = 0; x < size; ++x) {
    const u = (x + .5) / size, v = (y + .5) / size
    if (alpha(frame, u, v) < 250) continue
    const key = touch(zones, u, v)
    if (keys.delete(key)) selected.set(key, [x, y])
  }
  assert.equal(keys.size, 0)
  return selected
}

test('真库双尺寸双向点按两包及 A/B 网格，核对实体、默认分区、特效、原格和每个手动动作', t => {
  const run = runner(t, 'input')
  const root = scratch(t)
  writeGrids(root)
  for (const dir of [...official, join(root, 'a'), join(root, 'b')]) {
    const pack = verified(dir)
    const { m, bytes, check } = pack
    const { event, manual } = bindings(m)
    const base = event('pose.base').frames[0]
    for (const size of points) for (const sign of [-1, 1]) {
      const selected = targets(pack, size)
      const rows = run(bytes, size, 'touch', sign, ...[...selected.values()].flat())
      function response(tag, code, clip) {
        const images = new Set(), times = []
        while (rows[0]?.[0] === tag) {
          const row = rows.shift()
          assert.equal(row[2], code)
          const digest = check(row, clip)
          if (digest) {
            images.add(digest)
            times.push([row[1], row[4]])
          }
        }
        if (tag === 'offer' || tag === 'timeout') {
          const stops = ends(clip)
          assert.deepEqual(times, clip.frames.map((logical, i) => [i ? stops[i - 1] : 0, logical]))
          assert(images.size >= 2, clip.id)
        } else assert.equal(images.size, 2, clip.id)
      }
      for (const [i, key] of [...selected.keys()].entries()) {
        const reaction = m.events[key]?.reaction
        const effect = reaction ? m.reactions[reaction].fx : 'none'
        assert.deepEqual(rows.shift(), ['press', i, base, physical(m, base), ['none', 'heart', 'spark'].indexOf(effect)])
        response('touch', key === 'touch.pat' ? 1013 : 1014, event(key))
      }
      for (const [i, clip] of manual.entries()) {
        assert.deepEqual(rows.shift(), ['menu', i])
        if (!clip.acceptWindowMs) response('manual', 1018, clip)
        else {
          assert.equal(i, 0)
          const timeout = event('invite.timeout')
          response('offer', 1016, clip)
          response('timeout', 1128, timeout)
          assert.deepEqual(rows.shift(), ['window', ...clip.acceptWindowMs, ends(clip).at(-1), ends(timeout).at(-1)])
          response('hit', 1017, event('invite.hit'))
        }
      }
      assert.deepEqual(rows, [])
    }
  }
})

test('真库左右贴边、顶角、换握、松钩、上抛和短反应在逐毫秒、next_ms 和 60 Hz 下都可见', t => {
  const run = runner(t, 'contact')
  for (const dir of official) {
    const { bytes, m, check } = verified(dir)
    const removed = structuredClone(m)
    for (const key of ['edge.peek', 'edge.climb', 'edge.hang', 'edge.hang_drop', 'land.climb']) {
      delete removed.events[key]
    }
    delete removed.actions.find(a => a.id === m.events['edge.climb']).stepFrames
    for (const size of points) {
      for (const sign of [-1, 1]) contacts(clock => run(bytes, size, clock, sign), check, size, sign)
      assert.deepEqual(run(removed, size, 1, 0), [])
    }
  }
})

test('两包真库三次采样后才离地，精确切换准备、上升、下降和接窗原格，减弱和采样失败回退', t => {
  const run = runner(t, 'roam')
  for (const dir of official) {
    const { m, bytes, check } = verified(dir)
    for (const size of points) {
      for (const kind of ['fly', 'hop']) flight(m, clock => run(bytes, size, clock, kind), check, kind)
      assert.deepEqual(run(bytes, size, 0, 'reduced'), [])
      for (const mode of ['failed', 'reduce_air']) {
        const interrupted = run(bytes, size, 1, mode)
        const fall = bindings(m).event('air.fall')
        const logical = mode === 'failed' ? fall.frames[0] : fall.reduced
        assert.deepEqual(interrupted.pop(), ['fallback', 79, 1006, m.actions.indexOf(fall) + 1, logical, physical(m, logical)])
        assert.equal(interrupted.at(-1)[2], 1602)
        for (const row of interrupted) check(row)
      }
    }
    const removed = structuredClone(m)
    for (const key of Object.keys(m.events)) if (key.startsWith('roam.')) delete removed.events[key]
    for (const size of points) assert.deepEqual(run(removed, size, 0, 'absent'), [])
  }
})

function coverage(grid, starts, all) {
  assert.equal(starts.length, 2)
  assert.equal(all.length, 3)
  assert.deepEqual(all.slice(0, 2), starts)
  assert.deepEqual([...new Set(all)].sort(), grid === 'a' ? ['tap'] : ['flash', 'tap'])
}

test('网格 A/B 原 25 秒两次自主启动，继续同一场景至第三次，等待期间无位移', t => {
  const run = runner(t, 'input'), root = scratch(t)
  writeGrids(root)
  for (const grid of ['a', 'b']) {
    const { bytes, m, check } = verified(join(root, grid))
    for (const size of points) {
      const starts = [], all = []
      for (const row of run(bytes, size, 'passive')) {
        const [tag, ms, code] = row
        assert.equal(tag, 'start')
        assert(ms % 100 === 0 && ms <= 60000)
        const clip = bindings(m).event(code === 1201 ? 'idle.look' : 'idle.play')
        check(row, clip)
        if (ms <= 25000) starts.push(clip.id)
        all.push(clip.id)
      }
      coverage(grid, starts, all)
    }
  }
  coverage('b', ['tap', 'tap'], ['tap', 'tap', 'flash'])
  assert.throws(() => coverage('b', ['tap', 'tap'], ['tap', 'tap', 'tap']))
  assert.throws(() => coverage('b', ['tap', 'flash'], ['flash', 'tap', 'tap']))
  assert.throws(() => coverage('b', ['tap', 'flash'], ['tap', 'flash', 'other']))
  assert.throws(() => coverage('a', ['tap', 'tap'], ['tap', 'tap', 'flash']))
})

test('单意图轮换两个实体变体，只有次选的可见分区能发票，隐藏默认不参选', t => {
  const run = runner(t, 'input'), root = scratch(t)
  writeGrids(root)
  const { m, atlas } = verified(join(root, 'b'))
  m.events = { 'pose.base': 'sit', 'idle.look': ['tap', 'flash'], 'touch.part.face': 'blink' }
  m.defaults = { 'idle.look': 'blink' }
  m.manual = []
  delete m.actions[0].zones
  m.actions[3].zones = 'front'
  const check = atlasCheck(m, atlas)
  for (const size of points) {
    const rows = run(m, size, 'variants')
    const played = rows.map(row => {
      const [tag, , code, action, logical, , , , zone] = row
      assert.equal(tag, 'variant')
      assert.equal(code, 1201)
      const clip = m.actions[action - 1]
      assert.equal(logical, clip.frames[0])
      assert.equal(zone, Number(clip.id === 'flash'))
      check(row, clip)
      return clip.id
    })
    // The new profile's seed picks the first slot, then the cursor rotates.
    assert.deepEqual(played.slice(0, 2).sort(), ['flash', 'tap'])
    assert.deepEqual(played.slice(2), played.slice(0, 2))
  }
})

test('网格不因同名、步行、滑翔或原地跳而离地，只有完整的直绑组能选取相应路线', t => {
  const run = runner(t, 'roam'), root = scratch(t)
  writeGrids(root)
  for (const grid of ['a', 'b']) {
    const { bytes, m, atlas } = verified(join(root, grid))
    for (const size of points) assert.deepEqual(run(bytes, size, 0, 'absent'), [])
    const [base, , tap] = m.actions
    delete base.zones
    delete m.zones
    delete m.defaults
    delete m.manual
    m.facing = 'left'
    m.defaultName = m.displayName = '折纸'
    m.packId = grid === 'a' ? '00ec0ba7-15c6-44b2-ab28-35b72523b0a2' : '92e98cf3-abcb-4064-8dce-f2c2a7e51567'
    m.actions = [base, tap, { id: 'roam.fly.up', frames: [5, 4], fps: 12, loop: true }]
    for (const extra of [{}, { 'travel.walk': 'roam.fly.up' }, { 'air.glide': 'roam.fly.up' },
      { 'idle.hop': 'tap', 'air.rise': 'roam.fly.up', 'answer.hop': 'tap' }]) {
      m.events = { 'pose.base': 'sit', ...extra }
      for (const size of points) assert.deepEqual(run(m, size, 0, 'absent'), [])
    }

    // Identical artwork and arbitrary clip names, different capabilities.
    m.actions = [
      { id: 'last', frames: [2, 1], ms: [40, 40] }, base,
      { id: 'first', frames: [0, 5], ms: [270, 350] },
      { id: 'next', frames: [4, 3], fps: 12, loop: true }
    ]
    for (const kind of ['fly', 'hop']) {
      const key = 'roam.' + kind, ready = kind === 'fly' ? 1601 : 1604
      m.events = { 'pose.base': 'sit', [key + '.ready']: 'first', [key + '.up']: 'next', [key + '.down']: 'last' }
      const check = atlasCheck(m, atlas)
      for (const size of points) {
        const rows = run(m, size, 1, kind, m.facing)
        assert.deepEqual([...new Set(rows.map(row => row[2]))], [ready, ready + 1, ready + 2, 1117])
        const frames = rows.map(row => check(row, row[2] === 1117 ? base : undefined))
        for (const code of [ready, ready + 1, ready + 2]) {
          assert.equal(new Set(frames.filter((_, i) => rows[i][2] === code)).size, 2)
        }
        if (kind === 'hop') assert.deepEqual(run(m, size, 1, 'too_high'), [['declined']])
      }
    }
  }
})
