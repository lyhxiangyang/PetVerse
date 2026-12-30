import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { existsSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { bindings } from '../../tools/native-pack.mjs'
import { copy, decode, encode, tile } from '../tools/png.mjs'
import { read, run, scratch } from './author-helpers.mjs'
import { boat, withoutBubbles } from './bubble-fixture.mjs'

const keys = ['bubble.lift', 'bubble.pop']
const missing = /manifest\.json \(-5\)/

test('作者工具按交付分镜列出双包泡泡实格、起止时刻和减弱格', () => {
  for (const [name, id, tiles, stops, still, columns] of [
    ['starmoon', 'bubble.lift', [255, 59, 58, 218, 94], [460, 620, 855, 1140, 1250], 255, 16],
    ['starmoon', 'bubble.pop', [198, 197, 189, 94], [190, 350, 860, 1000], 189, 16],
    ['qingya', 'bubble.lift', [214, 215, 216, 6], [200, 485, 1005, 1130], 216, 14],
    ['qingya', 'bubble.pop', [217, 218, 219, 6], [210, 590, 975, 1100], 218, 14]
  ]) {
    const dir = fileURLToPath(new URL('../' + name, import.meta.url))
    const result = run(['action', dir, id])
    assert.deepEqual([result.id, result.cell, result.loop, result.reducedTile], [id, 256, false, still])
    assert.deepEqual(result.beats.map(b => [b.start, b.end, b.tile, b.x, b.y]), tiles.map((n, i) =>
      [stops[i - 1] ?? 0, stops[i], n, n % columns * 256, Math.floor(n / columns) * 256]))
  }
})

function fixture(t) {
  const root = scratch(t), dir = join(root, '纸舟'), dest = join(root, '另存')
  const m = boat(dir)
  const write = data => writeFileSync(join(dir, 'manifest.json'), JSON.stringify(data))
  function check(data, unused = 0) {
    write(data)
    const [{ hints }] = run(['check', dir])
    assert.equal(hints.length, unused)
    const { event } = bindings(data)
    for (const key of keys) if (data.events[key]) assert.equal(event(key).id, data.events[key])
  }
  function reject(change, error = /manifest\.json \(-6\)/) {
    const bad = structuredClone(m)
    change(bad)
    write(bad)
    run(['clone', dir, dest], error)
    assert(!existsSync(dest))
    assert.throws(() => bindings(bad), { name: 'AssertionError' })
  }
  return { dir, dest, m, check, reject, write }
}

test('泡泡可独立声明，旧 6/7 可省略，残组、默认、反应和跨用途复用均拒绝', t => {
  const { dir, dest, m, check, reject } = fixture(t)
  for (const schema of [6, 7]) check({ ...withoutBubbles(m), schema }, 2)
  check(m)
  reject(x => { x.schema = 6 })
  reject(x => { x.events['bubble.extra'] = 'sail' }, missing)
  reject(x => { x.events['bubble.lift'] = 'sink' })
  reject(x => {
    x.defaults = { 'bubble.lift': 'sail', 'bubble.pop': 'sink' }
    x.events = { 'pose.base': 'rest' }
  })
  for (const key of keys) {
    const id = m.events[key]
    reject(x => { delete x.events[key] }, /manifest\.json \(-6\).*incomplete bubble group/)
    reject(x => { x.events[key] = 'missing' }, missing)
    reject(x => { x.events[key] = [id] })
    reject(x => { x.defaults = { [key]: id } })
    reject(x => { x.reactions = { unused: { clip: id } } })
    reject(x => {
      x.reactions = { named: { clip: id } }
      x.events[key] = { reaction: 'named' }
    })
    reject(x => { x.manual = [{ name: '独奏', clip: id }] })
    reject(x => { x.events['pose.stand'] = id })
    reject(x => { x.events['answer.rest'] = id })
    reject(x => { x.events['idle.look'] = [id] })
    reject(x => { x.defaults = { 'touch.pat': id } })
  }
  const shared = structuredClone(m)
  shared.actions[0].frames = [1, 2, 3] // Same opening, different ending.
  check(shared)
  const { packId } = run(['clone', dir, dest])
  assert.deepEqual(read(dest), { ...shared, packId })
})

test('泡泡首两拍各满 80 ms、总长 300–1800 ms，别名、分区、pose 与两种接续均拒绝', t => {
  const { dir, m, check, reject } = fixture(t)
  m.transitions = { poses: { front: 0, side: 1 }, path: [0] }
  m.zones = { bow: [{ part: 'tip', rect: [.25, .25, .75, .75] }] }
  m.actions[1].zones = 'bow'
  m.actions.push({ id: 'nod', frames: [1, 0], fps: 5 })
  m.events['touch.part.tip'] = 'nod'
  check(m)
  for (const [index, alias] of [[0, 8], [2, 7]]) {
    for (const options of [
      { frames: [1], ms: [300] }, { frames: [1, 1, 0] }, { ms: [79, 121, 100] }, { ms: [121, 79, 100] },
      { ms: [80, 80, 139] }, { ms: [900, 800, 101] }, { loop: true }, { mirror: 'never' },
      { zones: 'bow' }, { pose: 'front' }, { autoJoin: { limit: 1, fps: 60 } },
      { manualJoin: { limit: 1, fps: 60 } }, { stepFrames: 2 }, { gait: { startOrder: [0, 1] } },
      { acceptWindowMs: [80, 220] }, { reduced: 9 }
    ]) reject(x => Object.assign(x.actions[index], options))
    reject(x => { x.actions[index].frames[1] = alias }, /manifest\.json \(-6\).*distinct cells/)
  }
  reject(x => { x.events['touch.part.tip'] = 'sail' })
  reject(x => { x.events['idle.play'] = ['nod', 'sink'] })
  reject(x => { x.defaults = { 'touch.part.tip': 'sail' } }) // Shadowed, still forbidden.
  Object.assign(m.actions[0], { frames: [3, 4], ms: [1720, 80] })
  delete m.actions[0].reduced
  delete m.actions[2].ms
  Object.assign(m.actions[2], { frames: [1, 2, 0, 1], fps: 12 })
  check(m)
  assert.deepEqual(run(['action', dir, 'sail']).beats.map(b => [b.start, b.end, b.tile]),
    [[0, 84, 2], [84, 167, 1], [167, 250, 0], [250, 334, 2]])
  assert.equal(run(['action', dir, 'sink']).reducedTile, 5)
  reject(x => { x.actions[2].fps = 13 })
})

test('泡泡的真图格不能靠透明、单点、仅镜像或两种相同结局通过检查与另存', t => {
  const { dir, dest, m, check, write } = fixture(t)
  check(m)
  const path = join(dir, 'atlas.png'), original = readFileSync(path)
  function badArt(change, error) {
    const atlas = decode(original)
    const frames = Array.from({ length: 9 }, (_, n) => tile(atlas, n, m.cell))
    change(frames)
    for (const [i, frame] of frames.entries()) copy(atlas, frame, i % 3 * m.cell, Math.floor(i / 3) * m.cell)
    const png = encode(atlas)
    writeFileSync(path, png)
    write({ ...m, sha256: { ...m.sha256, 'atlas.png': createHash('sha256').update(png).digest('hex') } })
    run(['clone', dir, dest], error)
    assert(!existsSync(dest))
  }
  for (const [first, second, still, code] of [[2, 1, 4, 1901], [5, 3, 8, 1902]]) {
    const same = new RegExp(code + '.*首两拍相同')
    badArt(f => { f[first].data.fill(0) }, new RegExp('物理格 ' + first + ' 没有可见像素'))
    for (const i of [first, second, still]) {
      badArt(f => { f[i].data.fill(0); f[i].data[3] = 8 }, new RegExp(code + '.*96.*不可见'))
    }
    badArt(f => { f[still].data.fill(0); f[still].data[4 * (7 * 128 + 7) + 3] = 16 },
      new RegExp(code + '.*104.*减弱格.*不可见'))
    badArt(f => { f[second] = f[first] }, same)
    badArt(f => {
      f[first].data.copy(f[second].data)
      f[second].data[0] = 255
      f[second].data[4 * (64 * 128 + 64)] = 0
    }, same)
    badArt(f => {
      const a = f[first].data, b = f[second].data
      for (let y = 24; y < 48; ++y) a.fill(255, 4 * (y * 128 + 24), 4 * (y * 128 + 54))
      for (let i = 0; i < 128 * 128; ++i) b.writeUInt32LE(a.readUInt32LE(i * 4), 4 * (i + 127 - 2 * (i % 128)))
    }, new RegExp(code + '.*仅镜像'))
  }
  badArt(f => { f[4] = f[8] }, /1901\/1902.*减弱结局无法区分/)
  badArt(f => { f[5] = f[2]; f[3] = f[1] }, /1901\/1902.*普通结局无法区分/)
  // 220 ms split into 100 + 120. Same rendered path, with either the
  // same logical frame or identical pixels copied into another cell.
  Object.assign(m.actions[0], { frames: [1, 2, 2, 0], ms: [80, 100, 120, 1500] })
  badArt(() => {}, /普通结局无法区分/)
  m.actions[0].frames[2] = 4
  badArt(f => { f[3] = f[1] }, /普通结局无法区分/)
  for (const args of [['check', dir], ['action', dir, 'sink']]) run(args, /普通结局无法区分/)
})
