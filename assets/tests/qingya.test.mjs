import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readdirSync } from 'node:fs'
import { test } from 'node:test'
import { samples } from '../../tools/native-pack.mjs'
import { decode, tile } from '../tools/png.mjs'
import { formatManifest } from '../tools/write-images.mjs'
import { alpha, ends, physical, readQingya, touch } from './qingya.mjs'

const duration = action => ends(action).at(-1)
const frames = action => [...action.frames, action.reduced]
const parts = ['sprout', 'face', 'umbrella', 'boots'].map(name => 'touch.part.' + name)

// Largest solid square ending at each 96 pt pixel, common to all beats of one action.
function draggable(images) {
  const s = new Uint8Array(96 * 96)
  for (let y = 0; y < 96; y++) for (let x = 0; x < 96; x++) {
    if (!images.every(frame => alpha(frame, (x + .5) / 96, (y + .5) / 96) >= 128)) continue
    const i = y * 96 + x
    s[i] = x && y ? 1 + Math.min(s[i - 1], s[i - 96], s[i - 97]) : 1
    if (s[i] >= 20) return true
  }
  return false
}

test('晴芽图集支持 1 到 256 格，末格落在最后一行且填充计入格数上限', async () => {
  const { layout } = await import('../tools/qingya/build.mjs')
  for (let count = 1; count <= 256; count++) {
    const { columns, rows } = layout(count)
    assert(Number.isInteger(columns) && columns > 0 && columns * rows <= 256, '布局 ' + count)
    assert.equal(Math.floor((count - 1) / columns), rows - 1, '末格 ' + count)
  }
  for (const [count, columns, rows] of [[1, 1, 1], [123, 12, 11], [251, 16, 16], [256, 16, 16]]) {
    assert.deepEqual(layout(count), { columns, rows })
  }
  for (const count of [-1, 0, 1.5, 257]) assert.throws(() => layout(count), '格数 ' + count)
})

test('晴芽 1.0.0 独立包', async t => {
  const { m, files, atlas, event, manual, autonomy } = readQingya()
  const image = i => tile(atlas, physical(m, i), m.cell)
  const base = event('pose.base')

  await t.test('离线重建两张原图和原始清单，压缩摘要取自交付字节', async () => {
    const { render } = await import('../tools/qingya/build.mjs')
    const source = readdirSync(new URL('../qingya-source/', import.meta.url))
    const sheets = 'air bud glide greet home land middle palm play post rest run splash step turn walk'.split(' ')
    assert.deepEqual(source.filter(name => name !== 'prompts.md').sort(), sheets.map(name => name + '.png'))
    const rebuilt = render()
    const portrait = decode(files['portrait.png'])
    assert.deepEqual([portrait.width, portrait.height], [512, 512])
    assert(rebuilt.portrait.data.equals(portrait.data), 'portrait.png')
    assert(rebuilt.atlas.data.equals(atlas.data), 'atlas.png')
    // inspectImages already verified both file digests. zlib output can vary by platform.
    const expected = formatManifest({ ...rebuilt.manifest, sha256: m.sha256 })
    assert(files['manifest.json'].equals(Buffer.from(expected)), 'manifest.json')
  })

  await t.test('123 个连续实画格无重复且各留三像素透明边，末行剩余九格全空', () => {
    const logical = [...m.actions.flatMap(frames), ...(m.transitions?.path ?? [])]
    const used = new Set(logical.map(i => physical(m, i)))
    assert.deepEqual(used, new Set(Array.from({ length: 123 }, (_, i) => i)))
    const seen = new Set()
    for (let i = 0; i < m.rows * m.columns; i++) {
      const { data, width } = tile(atlas, i, m.cell)
      if (!used.has(i)) {
        assert(data.every(b => !b), '未使用的实画格 ' + i)
        continue
      }
      let solid = 0
      for (let y = 0; y < width; y++) for (let x = 0; x < width; x++) {
        const a = data[(y * width + x) * 4 + 3]
        if (a >= 128) solid++
        if (a && Math.min(x, y, width - 1 - x, width - 1 - y) < 3) assert.fail('越界 ' + i)
      }
      assert(solid >= .18 * width ** 2, '实体占比 ' + i)
      seen.add(createHash('sha256').update(data).digest('hex'))
    }
    assert.equal(seen.size, used.size, '重复或缺失物理格')
  })

  await t.test('每个动作都有稳定的 20 点拖动区，坐姿和站姿靴底贴合基线', () => {
    for (const a of m.actions) {
      assert(Number.isInteger(a.reduced), a.id)
      const images = [...new Set(frames(a))].map(image)
      assert(draggable(images), a.id)
      if (a === base || a === event('pose.stand')) for (const { data } of images) {
        const last = data.findLastIndex((value, i) => i % 4 === 3 && value >= 128)
        assert.equal(Math.floor(last / (4 * m.cell)), m.baseline, a.id)
      }
    }
  })

  await t.test('坐姿、站姿和休息分区按声明顺序命中实体，另留普通摸摸', () => {
    const stand = event('pose.stand'), rest = event('pose.rest')
    assert.deepEqual([base.zones, stand.zones, rest.zones], ['seated', 'standing', 'resting'])
    assert.equal(base.frames[0], 6)
    assert.equal(new Set([...parts, 'touch.pat'].map(event)).size, 5)
    for (const action of [base, stand, rest]) {
      assert.equal(action.mirror ?? 'follow', 'follow')
      const zones = m.zones[action.zones]
      const expected = zones.map(z => 'touch.part.' + z.part)
      if (action !== rest) expected.push(...parts, 'touch.pat')
      for (const i of new Set(frames(action))) for (const size of [96, 104]) {
        const frame = image(i), hit = new Set()
        for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
          const u = (x + .5) / size, v = (y + .5) / size
          if (alpha(frame, u, v) >= 128) hit.add(touch(zones, u, v))
        }
        for (const key of expected) assert(hit.has(key), [action.id, i, size, key].join(' '))
      }
    }
    const first = image(base.frames[0]), zones = m.zones[base.zones]
    for (const [u, v, result] of [[.43, .42, 'touch.part.face'], [.32, .72, 'touch.part.umbrella'],
      [.68, .72, 'touch.pat']]) {
      assert.equal(touch(zones, u, v), result)
      assert(alpha(first, u, v) >= 128, '默认实体采样 ' + u)
      for (const size of [96, 104, 192]) {
        const center = n => (Math.floor(n * size) + .5) / size
        assert(alpha(first, center(u), center(v)) >= 128, '透明采样点 ' + u)
        assert.equal(touch(zones, center(u), center(v)), result, '不稳定的采样点 ' + u)
      }
    }
  })

  await t.test('起落提示和落地收势遵守核心时钟，滑翔循环不重复开伞', () => {
    const bound = { ...m.defaults, ...m.events }
    for (const key of ['travel.walk', 'travel.run', 'drag.hold', 'air.rise', 'air.fall', 'air.apex',
      'air.glide', 'land', 'land.hard', 'land.glide', 'land.soft', 'land.throw', 'hover.greet',
      'chat.greet', 'chat.affection', 'chat.joke']) assert(key in bound, key)
    for (const key of ['edge.peek', 'edge.climb', 'edge.hang', 'answer.spark', 'answer.roll']) {
      assert(!(key in bound), key)
    }
    assert(autonomy.length >= 3)
    assert.deepEqual(['greet', 'affection', 'joke'].map(k => event('chat.' + k).id), ['wave', 'peekaboo', 'tease'])
    const apex = event('air.apex'), glide = event('air.glide')
    assert.deepEqual([duration(event('air.fall')), duration(apex), glide.loop], [167, 167, true])
    assert(glide.ms[0] > duration(apex), '顶点动画把撑伞首拍完全盖住了')
    assert(glide.frames.every(i => !apex.frames.includes(i)), '滑翔循环重新开伞')
    assert.equal(new Set(['hard', 'soft', 'glide', 'throw'].map(k => event('land.' + k))).size, 4)
    for (const key of Object.keys(bound)) {
      const a = event(key)
      if (/^(drag\.(?!hold)|throw\.|place\.|air\.(apex|ceiling|wall)|ledge\.|travel\.turn)/.test(key)) {
        assert(duration(a) <= 180, key)
      }
      if (/^land($|\.)/.test(key)) assert(duration(a) <= (m.transitions ? 183 : 350), key)
    }
  })

  await t.test('击掌窗口内掌心实心，表演末项踩水花在 400 ms 内切帧至少两次', () => {
    const offer = event('invite.offer'), hit = event('invite.hit'), timeout = event('invite.timeout')
    const [open, close] = offer.acceptWindowMs
    assert.deepEqual([open, close, duration(offer)], [360, 3360, 3360])
    assert.equal(ends(offer)[2], open)
    for (const i of new Set(frames(offer).slice(3))) assert(alpha(image(i), .69, .58) >= 128, '掌心 ' + i)
    assert.deepEqual([duration(hit), duration(timeout)], [690, 470])
    assert(!offer.frames.some(i => hit.frames.includes(i)))
    assert(!timeout.frames.some(i => hit.frames.includes(i)))
    assert.equal(manual[0], offer)
    assert(!manual.includes(hit) && !manual.slice(1).includes(offer))
    assert(new Set(manual.slice(1)).size >= 4)
    assert.deepEqual(m.manual.map(item => item.name), ['撑伞', '伞下听雨', '寄晴信', '嫩芽接雨', '伸懒腰', '踩水花'])
    const splash = manual.at(-1), stops = ends(splash)
    assert(stops.at(-1) > 400)
    const tiles = samples.map(ms => physical(m, splash.frames[stops.findIndex(end => ms < end)]))
    assert(tiles.filter((v, i) => i && v !== tiles[i - 1]).length >= 2)
  })
})
