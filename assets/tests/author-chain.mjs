import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { existsSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { bindings } from '../../tools/native-pack.mjs'
import { copy, decode, encode, tile } from '../tools/png.mjs'
import { read, run, scratch } from './author-helpers.mjs'
import { paper, withoutChains } from './chain-fixture.mjs'

function fixture(t) {
  const root = scratch(t), dir = join(root, '纸'), dest = join(root, '另存')
  const m = paper(dir)
  const write = data => writeFileSync(join(dir, 'manifest.json'), JSON.stringify(data))
  function check(data) {
    write(data)
    const result = run(['check', dir])[0]
    const { event } = bindings(data)
    for (const { from, to } of data.chains ?? []) {
      const key = from === to ? 'chain.repeat' : 'chain.pair'
      assert.equal(event(key).id, data.events[key])
    }
    return result
  }
  function reject(change, error = /manifest\.json \(-6\)/) {
    const bad = structuredClone(m)
    change(bad)
    write(bad)
    run(['clone', dir, dest], error)
    assert(!existsSync(dest))
  }
  return { dir, dest, m, check, reject }
}

test('接龙只来自 schema 7 显式声明，旧包、单种收尾及同动作异名部位分别处理', t => {
  const { dir, dest, m, check, reject } = fixture(t)
  assert.deepEqual(check(m).hints, [])
  assert.equal(check(m).usedTiles, 9)
  const legacy = withoutChains(m)
  for (const schema of [6, 7]) assert.equal(check({ ...legacy, schema }).hints.length, 2)
  reject(x => { x.schema = 6 })
  for (const key of ['chain.pair', 'chain.repeat']) {
    const partial = structuredClone(m)
    partial.chains = partial.chains.filter(r => (r.from === r.to) === (key === 'chain.repeat'))
    const other = key === 'chain.pair' ? 'chain.repeat' : 'chain.pair'
    delete partial.events[other]
    assert.equal(check(partial).hints.length, 1)
    reject(x => { delete x.events[key] })
    reject(x => { x.chains = partial.chains })
    reject(x => { delete x.chains; delete x.events[other]; x.schema = 6 })
    reject(x => { x.events[key] = [x.events[key]] })
    reject(x => { x.defaults = { [key]: x.events[key] } })
    reject(x => { x.events[key] = { reaction: 'shine' } })
    reject(x => { x.reactions.spare = { clip: x.events[key] } })
    reject(x => { x.manual = [{ name: '试演', clip: x.events[key] }] })
  }
  reject(x => { delete x.chains })
  reject(x => { x.chains = [] }, /manifest\.json \(-4\)/)
  reject(x => { x.chains.push(x.chains[0]) }, /duplicate chain source/)
  reject(x => { x.chains = Array(17).fill(x.chains[0]) }, /manifest\.json \(-4\)/)
  reject(x => { x.chains[0].tag = 'other' })
  reject(x => { x.chains[0].mark = 'snow' })
  reject(x => { x.events['chain.repeat'] = 'unfold' })
  reject(x => { delete x.actions[1].zones }, /manifest\.json \(-5\)/)
  for (const part of ['ear', 'heel']) {
    const key = 'touch.part.' + part
    reject(x => { delete x.events[key] }, /manifest\.json \(-5\)/)
    reject(x => { delete x.events[key]; x.defaults = { [key]: 'press' } }, /manifest\.json \(-5\)/)
  }
  reject(x => { delete x.reactions.shine.clip }, /manifest\.json \(-[56]\)/)
  reject(x => { x.actions[2].loop = true })
  reject(x => { x.chains[0].from = 'missing' }, /manifest\.json \(-5\)/)
  // A legal non-base source is reachable only after a different pose.
  const variant = structuredClone(m)
  variant.reactions.base = { clip: 'paper' }
  variant.events['pose.base'] = { reaction: 'base' }
  variant.zones.side = variant.zones.front.splice(1, 1)
  variant.actions.push({ id: 'side', frames: [1, 0], fps: 4, loop: true, zones: 'side' })
  variant.events['pose.stand'] = 'side'
  assert.deepEqual(check(variant).hints, [])
  assert.deepEqual(run(['action', dir, 'unfold']).beats.map(b => [b.start, b.end, b.tile]),
    [[0, 60, 4], [60, 140, 3], [140, 550, 0]])
  const { packId } = run(['clone', dir, dest])
  assert.deepEqual(read(dest), { ...variant, packId })
})

test('接龙两端按原画边界与首区判定，遮挡、错区、无解、越界和像素过窄都拒绝', t => {
  const { m, check, reject } = fixture(t)
  assert(1 - (1 - .288) > .288)
  assert.deepEqual(check(m).hints, [])
  const miss = /chain anchor misses/
  reject(x => { x.zones.front[3].closed[2] = false }, miss)
  reject(x => { x.chains[0].at = [.31, .3] }, miss)
  reject(x => { x.zones.front.unshift({ part: 'empty', rect: [.25, .64, .3, .76] }) }, miss)
  reject(x => { x.zones.front.unshift({ part: 'empty', rect: [.55, .15, .85, .5] }) }, /manifest\.json \(-5\)/)
  for (const at of [[0, .7], [1, .7], [.288, -1], [.288, 1], ['.288', .7]]) {
    reject(x => { x.chains[0].at = at })
  }
  reject(x => { x.zones.front[3].rect[0] = .2879 }, /chains\[0\].*未命中目标区/)
  reject(x => {
    x.zones.front[3].rect[0] = 0
    x.chains[0].at[0] = .06
  }, /容不下 16 点/)
})

test('接龙结尾校验独立用途、物理格、首拍、次拍、总长与 FPS 取整', t => {
  const { m, check, reject } = fixture(t)
  m.transitions = { poses: { front: 0, west: 1 }, path: [0] }
  for (const options of [
    { loop: true }, { zones: 'front' }, { mirror: 'never' }, { manualJoin: { limit: 1, fps: 60 } },
    { autoJoin: { limit: 1, fps: 60 } }, { stepFrames: 1 }, { gait: { startOrder: [0, 1] } },
    { acceptWindowMs: [120, 450] }, { frames: [3, 9, 1] }, { frames: [3], ms: [550] },
    { ms: [59, 81, 410] }, { ms: [181, 80, 310] }, { ms: [100, 79, 400] },
    { ms: [60, 80, 409] }, { ms: [180, 80, 1541] }
  ]) reject(x => Object.assign(x.actions[0], options))
  reject(x => {
    x.actions[0].pose = 'west'
  })
  delete m.actions[0].ms
  Object.assign(m.actions[0], { frames: [3, 4, 3, 4, 3, 4, 0, 1], fps: 12 })
  assert.deepEqual(check(m).hints, [])
  reject(x => { x.actions[0].fps = 13 }) // 77 + 77 ms
})

test('每张普通底姿和独立减弱底姿都要实心，接龙两拍和减弱格须在两档缩放后可见', t => {
  const { dir, dest, m, check } = fixture(t)
  const path = join(dir, 'atlas.png')
  const original = readFileSync(path)
  const badArt = (mutate, error) => {
    const image = decode(original)
    const frames = Array.from({ length: 9 }, (_, n) => tile(image, n, m.cell))
    mutate(frames)
    for (const [n, frame] of frames.entries()) copy(image, frame, n % 3 * m.cell, Math.floor(n / 3) * m.cell)
    const png = encode(image)
    writeFileSync(path, png)
    m.sha256['atlas.png'] = createHash('sha256').update(png).digest('hex')
    writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m))
    run(['clone', dir, dest], error)
    assert(!existsSync(dest))
  }
  assert.deepEqual(check(m).hints, [])
  for (const n of [0, 2, 1]) {
    // A single raw hole is almost invisible after filtering.
    badArt(frames => { frames[n].data[4 * (89 * 128 + 36) + 3] = 7 }, /chains\[0\].*透明/)
  }
  m.chains[0].at[1] = .641 // maps to row 82 at source and 96 pt, row 81 at 104 pt
  badArt(frames => { frames[0].data[4 * (81 * 128 + 36) + 3] = 0 }, /chains\[0\].*104.*透明/)
  for (const [n, event] of [[4, 1801], [8, 1802], [6, 1801], [7, 1802]]) {
    badArt(frames => {
      frames[n].data.fill(0)
      frames[n].data[4 * (7 * 128 + 7) + 3] = 16
    }, new RegExp(event + '.*104.*不可见'))
  }
  badArt(frames => { frames[3] = frames[4] }, /1801.*首两拍相同/)
  badArt(frames => {
    const a = frames[5].data, b = frames[8].data
    a.fill(255, 4 * (30 * 128 + 30), 4 * (30 * 128 + 55))
    for (let i = 0; i < 128 ** 2; ++i) b.writeUInt32LE(a.readUInt32LE(i * 4), (i + 127 - 2 * (i % 128)) * 4)
  }, /1802.*仅镜像/)
  for (const args of [['check', dir], ['action', dir, 'unfold']]) run(args, /1802.*仅镜像/)
})
