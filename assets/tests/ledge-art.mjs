import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { ledgeKeys, starId } from '../../tools/native-pack.mjs'
import { events } from '../../tools/builtin-events.mjs'
import { decode } from '../tools/png.mjs'
import { beforeVariants, physical } from './qingya.mjs'
import { auditChanges } from './chain-art.mjs'

// 0.12 release drawings in logical and physical order, before adding the
// 27 new drawings. No dependency on Git, zlib output or a second atlas.
const star = {
  first: 232, physical: 226, clips: 70, directory: 'source',
  physical14: '9d26c21c9a45b4e7ba48a4668224b0f613bcec4fa879feadd48e3ab8d8501a1b',
  logical14: '4d400a805acebd691d79de50fd07ad9f6a3ffef47bbc65f1c262032263812d61',
  motion14: 'c72e7ba742e68f186447ff51dae9b1b8052b925ad36895b1b5710d046d5f0250',
  logical13: 'abe9dba69c27c7442a0ce97528064a550525d09cc4a3f5581528b6cc2517aa48',
  physical13: '0fcc6b65ce7184f1948675da39ffff65c40ede28c1d300cf2729e5158303ce06',
  logicalHash: '526ad73ae2d19ed5e66e1a7336659097817b797803fc4841c80968ecfa3d0204',
  physicalHash: '2a99b533781c2a05f81e99b6979365806b36b2947d669b118d7592406da6c878',
  motion: '6a87ec1a588c73e7595ee77f100e23be715c4acebf35253204f55e93307f479a',
  sheets: {
    'star-bubble': 'f86cc8ca2e40ea53bbb20ddeee0e1ddb59818800adcbe923849746e5e201bdd1',
    'star-feather': '90f8777bf9781d73221feca5b6840decca7aab4f42222aa5f28342285ca53c9d',
    'star-hide-clear': 'b626fa5198c158a4be590a44db26f941debe9cbb24817a1de2601f63a20f7e7a',
    'star-fishing': '41fe27fd68cb8401fd6fbaa867d80a8a7bec32831f0fe359e867d584984f8a6f',
    'star-bridge': '3adcf84d877b394fb1e98923da04b7aff0513d21cb2e0bce878c9fa84074e82f'
  }
}
const qingya = {
  first: 175, physical: 175, clips: 82, directory: 'qingya-source',
  physical14: '352d4af6d3d9dac4262bc3f5a25c778e6d0b0bdd5ecfc64fb17a04892965a9d1',
  logical14: '352d4af6d3d9dac4262bc3f5a25c778e6d0b0bdd5ecfc64fb17a04892965a9d1',
  motion14: 'a1988698962a2e2ebc6d5d4d9cc9525451d935fe122060007ebc7cbca1889ed8',
  logical13: '052bacdbbcf609e6331067fe43666d334b73ad0f16dea347c1eac799e83d4437',
  physical13: '052bacdbbcf609e6331067fe43666d334b73ad0f16dea347c1eac799e83d4437',
  logicalHash: '9566181c00a299ca2035b5c95ac958225507040be5a7e4286fdad09c5a08d5bd',
  physicalHash: '9566181c00a299ca2035b5c95ac958225507040be5a7e4286fdad09c5a08d5bd',
  motion: '95920f4778be9d344c3bde9bd2807aa36f337406d6028a8f70be203d33d5280e',
  sheets: {
    'qingya-bubble': '04ef0fce553aeccc0efc561801f23025f988c17dd1215ab4831485ed0aa4bd51',
    'qingya-drop': 'c5244963ab35e1f9f605e5c24492d80b57a80a3498dc79de49e00070537d94ee',
    'qingya-welcome': '7edde90302d11fe115c0015280ab0fd528b4206e7258841a02998e6b714213e3',
    'qingya-hide': 'd57e133d111902de643e3ac31940e7491797d07835b5ee5af0b6f2461cc3c7f5',
    'qingya-fishing': '9f2afce0f19b10bd5bce52e0ead819c9be4e80ad48e15a49e46a9b8b79f4076a',
    'qingya-bridge': '576cac9bf7b91400fcf98ccfbfdf789c5bf7f50c65278c29e9014126041bdbc7'
  }
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex')

export function auditLedgeArt(m, image) {
  const ref = m.packId === starId ? star : qingya
  const original = ref === star ? m : beforeVariants(m)
  const prior = auditChanges(original)
  const old = Object.fromEntries(Object.entries(prior.events).slice(0, 90))
  const motion = [prior.actions.slice(0, ref.clips), old, m.zones, m.reactions, m.defaults, m.manual, m.transitions]
  assert.equal(hash(JSON.stringify(motion)), ref.motion, '0.12 动作、事件顺序及绑定')
  const logical = createHash('sha256'), unique = createHash('sha256')
  const cells = new Set()
  const priorCount = ref === star ? 261 : 214
  for (let i = 0; i < priorCount; i++) {
    if (i === ref.first) {
      assert.equal(cells.size, ref.physical)
      assert.equal(logical.copy().digest('hex'), ref.logicalHash, '0.12 逻辑格 RGBA')
      assert.equal(unique.copy().digest('hex'), ref.physicalHash, '0.12 物理格 RGBA')
    }
    if (i === ref.first + 27) {
      assert.equal(cells.size, ref.physical + 27)
      assert.equal(logical.copy().digest('hex'), ref.logical13, '0.13 逻辑格 RGBA')
      assert.equal(unique.copy().digest('hex'), ref.physical13, '0.13 物理格 RGBA')
    }
    const data = image(i).data, index = physical(m, i)
    logical.update(data)
    if (cells.has(index)) continue
    assert.equal(index, cells.size)
    cells.add(index)
    unique.update(data)
  }
  assert.equal(cells.size, ref === star ? 255 : 214)
  assert.equal(logical.digest('hex'), ref.logical14, '0.14 逻辑格 RGBA')
  assert.equal(unique.digest('hex'), ref.physical14, '0.14 物理格 RGBA')
  const previous = [original.actions.slice(0, ref === star ? 84 : 95),
    Object.fromEntries(Object.entries(original.events).slice(0, 102)),
    m.zones, m.reactions, m.defaults, m.manual, m.transitions, m.chains, m.cellMap?.slice(0, priorCount)]
  assert.equal(hash(JSON.stringify(previous)), ref.motion14, '0.14 动作、绑定、规则与旧映射')

  const source = new URL('../' + ref.directory + '/', import.meta.url)
  const notes = readFileSync(new URL('prompts.md', source), 'utf8')
  for (const [name, digest] of Object.entries(ref.sheets)) {
    const bytes = readFileSync(new URL(name + '.png', source))
    assert.equal(hash(bytes), digest, name)
    const { width, height } = decode(bytes, false)
    const landscape = ['qingya-drop', 'qingya-welcome', 'qingya-bubble'].includes(name)
    assert.deepEqual([width, height], landscape ? [1536, 1024] : [1254, 1254], name)
    const section = notes.split('](' + name + '.png)')[1]?.split('\n### ')[0]
    assert(section?.includes(digest), name + ' 原稿链接和摘要')
  }
  assert.equal(events.length, 102)
  assert.equal(new Set(events.map(([code]) => code)).size, 102)
  const oldCodes = events.slice(0, 100).map(([code, key, moon, rain]) => {
    if (code !== 1202 && code !== 1208) return [code, key, moon, rain]
    assert.deepEqual(rain, code === 1202 ? [30, 27] : [8, 32])
    return [code, key, moon, rain[0]]
  })
  assert.equal(hash(JSON.stringify(oldCodes)),
    '334516674120cb169e91d0d622e4500900525fd839bc93d14edfdd89b6f1549a', '0.14 的 100 码与双包动作号')
  assert.deepEqual(events.slice(100), [[1901, 'bubble.lift', 85, 96], [1902, 'bubble.pop', 86, 97]])
  assert.deepEqual(events.filter(([code]) => code >= 1800).map(([code, key]) => [code, key]),
    [[1801, 'chain.pair'], [1802, 'chain.repeat'], [1901, 'bubble.lift'], [1902, 'bubble.pop']])
  assert.deepEqual(Object.keys(m.events).slice(90, 100), ledgeKeys)
  const clips = prior.actions.slice(ref.clips)
  assert.deepEqual(clips.map(a => a.id), ledgeKeys)
  const added = new Set(clips.flatMap(a => a.frames))
  assert.deepEqual(added, new Set(Array.from({ length: 27 }, (_, i) => ref.first + i)))
  for (const i of added) assert.equal(physical(m, i), ref.physical + i - ref.first)
}
