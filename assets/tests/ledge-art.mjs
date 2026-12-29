import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { ledgeKeys, starId } from '../../tools/native-pack.mjs'
import { events } from '../../tools/builtin-events.mjs'
import { decode } from '../tools/png.mjs'
import { physical } from './qingya.mjs'

// 0.12 release drawings in logical and physical order, before adding the
// 27 new drawings. No dependency on Git, zlib output or a second atlas.
const star = {
  first: 232, physical: 226, clips: 70, directory: 'source',
  logicalHash: '526ad73ae2d19ed5e66e1a7336659097817b797803fc4841c80968ecfa3d0204',
  physicalHash: '2a99b533781c2a05f81e99b6979365806b36b2947d669b118d7592406da6c878',
  motion: '6a87ec1a588c73e7595ee77f100e23be715c4acebf35253204f55e93307f479a',
  sheets: {
    'star-hide-clear': 'b626fa5198c158a4be590a44db26f941debe9cbb24817a1de2601f63a20f7e7a',
    'star-fishing': '41fe27fd68cb8401fd6fbaa867d80a8a7bec32831f0fe359e867d584984f8a6f',
    'star-bridge': '3adcf84d877b394fb1e98923da04b7aff0513d21cb2e0bce878c9fa84074e82f'
  }
}
const qingya = {
  first: 175, physical: 175, clips: 82, directory: 'qingya-source',
  logicalHash: '9566181c00a299ca2035b5c95ac958225507040be5a7e4286fdad09c5a08d5bd',
  physicalHash: '9566181c00a299ca2035b5c95ac958225507040be5a7e4286fdad09c5a08d5bd',
  motion: '95920f4778be9d344c3bde9bd2807aa36f337406d6028a8f70be203d33d5280e',
  sheets: {
    'qingya-hide': 'd57e133d111902de643e3ac31940e7491797d07835b5ee5af0b6f2461cc3c7f5',
    'qingya-fishing': '9f2afce0f19b10bd5bce52e0ead819c9be4e80ad48e15a49e46a9b8b79f4076a',
    'qingya-bridge': '576cac9bf7b91400fcf98ccfbfdf789c5bf7f50c65278c29e9014126041bdbc7'
  }
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex')

export function auditLedgeArt(m, image) {
  const ref = m.packId === starId ? star : qingya
  const old = Object.fromEntries(Object.entries(m.events).slice(0, 90))
  const motion = [m.actions.slice(0, ref.clips), old, m.zones, m.reactions, m.defaults, m.manual, m.transitions]
  assert.equal(hash(JSON.stringify(motion)), ref.motion, '0.12 动作、事件顺序及绑定')
  const logical = createHash('sha256'), unique = createHash('sha256')
  const cells = new Set()
  for (let i = 0; i < ref.first; i++) {
    const data = image(i).data, index = physical(m, i)
    logical.update(data)
    if (cells.has(index)) continue
    assert.equal(index, cells.size)
    cells.add(index)
    unique.update(data)
  }
  assert.equal(cells.size, ref.physical)
  assert.equal(logical.digest('hex'), ref.logicalHash, '0.12 逻辑格 RGBA')
  assert.equal(unique.digest('hex'), ref.physicalHash, '0.12 物理格 RGBA')

  const source = new URL('../' + ref.directory + '/', import.meta.url)
  const notes = readFileSync(new URL('prompts.md', source), 'utf8')
  for (const [name, digest] of Object.entries(ref.sheets)) {
    const bytes = readFileSync(new URL(name + '.png', source))
    assert.equal(hash(bytes), digest, name)
    const { width, height } = decode(bytes, false)
    assert.deepEqual([width, height], [1254, 1254], name)
    const section = notes.split('](' + name + '.png)')[1]?.split('\n### ')[0]
    assert(section?.includes(digest), name + ' 原稿链接和摘要')
  }
  assert.equal(events.length, 98)
  assert.equal(new Set(events.map(([code]) => code)).size, 98)
  assert.deepEqual(Object.keys(m.events).slice(90), ledgeKeys)
  const clips = m.actions.slice(ref.clips)
  assert.deepEqual(clips.map(a => a.id), ledgeKeys)
  const added = new Set(clips.flatMap(a => a.frames))
  assert.deepEqual(added, new Set(Array.from({ length: 27 }, (_, i) => ref.first + i)))
  for (const i of added) assert.equal(physical(m, i), ref.physical + i - ref.first)
}
