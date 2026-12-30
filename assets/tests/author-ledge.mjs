import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { existsSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { bindings } from '../../tools/native-pack.mjs'
import { copy, decode, encode, tile } from '../tools/png.mjs'
import { read, run, scratch } from './author-helpers.mjs'
import { bridge, keys, limits, swatches } from './ledge-fixtures.mjs'

function fixture(t, selected) {
  const root = scratch(t), dir = join(root, '折纸'), dest = join(root, '另存')
  const m = swatches(dir, selected)
  const write = data => writeFileSync(join(dir, 'manifest.json'), JSON.stringify(data))
  function check(data) {
    write(data)
    assert.deepEqual(run(['check', dir])[0].hints, [])
    bindings(data)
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

test('十项窗沿能力按绑定验收，非循环的首拍、次拍、总时长及物理格都有边界', t => {
  const { dir, dest, m, check, reject } = fixture(t)
  check(m)
  const upper = structuredClone(m)
  for (const [key, [min, max]] of Object.entries(limits)) {
    const action = x => x.actions.find(a => a.id === x.events[key])
    Object.assign(action(upper), { frames: [2, 1, 0], ms: [100, 40, max - 140], mirror: 'follow' })
    for (const total of [min - 1, max + 1]) reject(x => { action(x).ms[1] = total - 40 })
    reject(x => { action(x).loop = true })
    reject(x => { action(x).frames[1] = 3 }) // Logical 1 and 3 alias physical 2.
    reject(x => { x.defaults = { [key]: x.events[key] } })
  }
  check(upper)
  const { packId } = run(['clone', dir, dest])
  assert.deepEqual(read(dest), { ...upper, packId })
  assert.deepEqual(run(['action', dir, 'fold6']).beats.map(b => [b.start, b.end, b.tile]),
    [[0, 100, 1], [100, 140, 2], [140, 600, 0]])
})

test('缺组可用，隐藏默认、残组、错绑、复用、别名及不适用的参数全部拒绝', t => {
  const { m, check, reject } = fixture(t)
  for (const key of [...keys.slice(0, 2), ...bridge]) {
    reject(x => { delete x.events[key] }, /manifest\.json \(-6\).*incomplete ledge group/)
  }
  reject(x => { for (const key of bridge) delete x.events[key] })
  reject(x => { x.events['ledge.balance'] = x.events['cross.point'] })
  reject(x => { x.events['ledge.balance'] = 'absent' }, /manifest\.json \(-5\)/)
  const key = 'ledge.fish', id = m.events[key]
  reject(x => { x.events[key] = [id] })
  reject(x => { x.manual = [{ name: '试播', clip: id }] })
  reject(x => { x.events['idle.play'] = id })
  reject(x => { x.reactions = { spare: { clip: id } } })
  reject(x => {
    x.reactions = { redirect: { clip: id, fx: 'spark' } }
    x.events[key] = { reaction: 'redirect' }
  })
  const action = x => x.actions.find(a => a.id === id)
  m.transitions = { path: [0], poses: { front: 0, side: 1 } }
  m.zones = { face: [{ part: 'eye', rect: [.3, .2, .7, .6] }] }
  m.actions[0].zones = 'face'
  m.events['touch.part.eye'] = 'tap'
  m.actions.push({ id: 'tap', frames: [2], ms: [100] })
  check(m)
  for (const options of [
    { frames: [1], ms: [800] }, { frames: [2, 2] }, { ms: [39, 761] }, { ms: [101, 699] },
    { frames: [1, 2, 0], ms: [100, 39, 661] }, { zones: 'face' }, { pose: 'front' },
    { autoJoin: { limit: 1, fps: 60 } }, { manualJoin: { limit: 1, fps: 60 } },
    { stepFrames: 2 }, { gait: { startOrder: [0, 1] } }, { acceptWindowMs: [100, 500] }, { mirror: 'never' }
  ]) reject(x => Object.assign(action(x), options))

  // FPS intervals use consecutive ceil endpoints, just like the public player.
  delete action(m).ms
  Object.assign(action(m), { fps: 25, frames: Array(10).fill([1, 2]).flat() })
  check(m)
  reject(x => { Object.assign(action(x), { fps: 26, frames: Array(11).fill([1, 2]).flat() }) })
})

test('作者工具在两档实际像素上拒绝同图、隐藏色、仅镜像和缩放后消失的首拍', t => {
  const { dir, dest, m, check } = fixture(t, ['ledge.nap'])
  const path = join(dir, 'atlas.png')
  const original = readFileSync(path)
  function rejectArt(change, error) {
    const atlas = decode(original)
    const first = tile(atlas, 2, m.cell)
    // Asymmetric opaque patch: a pure mirror has a different byte digest.
    for (let y = 24; y < 48; y++) first.data.fill(255, (y * 128 + 24) * 4, (y * 128 + 54) * 4)
    const other = tile(first, 0, m.cell)
    change(first.data, other.data)
    copy(atlas, first, 256)
    copy(atlas, other, 128)
    const png = encode(atlas)
    m.sha256['atlas.png'] = createHash('sha256').update(png).digest('hex')
    writeFileSync(path, png)
    writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m))
    run(['clone', dir, dest], error)
    assert(!existsSync(dest))
  }
  check(m)
  // Recalculate the digest on every mutation. All these manifests compile.
  const duplicate = /1705.*2\/1.*96.*首两拍相同/
  rejectArt(() => {}, duplicate)
  run(['check', dir], duplicate)
  run(['action', dir, 'fold4'], duplicate)
  rejectArt((_, b) => { b[0] = 255 }, duplicate)
  rejectArt((_, b) => { b[4 * (64 * 128 + 64)]++ }, duplicate)
  rejectArt((a, b) => {
    for (let i = 0; i < 128 * 128; ++i) b.writeUInt32LE(a.readUInt32LE(i * 4), (i + 127 - 2 * (i % 128)) * 4)
  }, /1705.*仅镜像/)
  // One 8-alpha source pixel passes the original raw-cell check, but its
  // entire contribution falls under the visible threshold when reduced.
  rejectArt(a => {
    a.fill(0)
    a[3] = 8
  }, /1705.*96.*不可见/)
  // At (7,7) the peak coverage is 9/16 at 96 and 1/4 at 104.
  rejectArt(a => {
    a.fill(0)
    a[4 * (7 * 128 + 7) + 3] = 16
  }, /1705.*104.*不可见/)
})
