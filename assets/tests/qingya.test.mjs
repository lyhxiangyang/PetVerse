import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readdirSync } from 'node:fs'
import { test } from 'node:test'
import { samples } from '../../tools/native-pack.mjs'
import { decode, tile } from '../tools/png.mjs'
import { cut } from '../tools/layers.mjs'
import { formatManifest } from '../tools/write-images.mjs'
import { checkPlay } from './play.mjs'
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
  for (const [count, columns, rows] of [[1, 1, 1], [123, 12, 11], [135, 12, 12], [251, 16, 16], [256, 16, 16]]) {
    assert.deepEqual(layout(count), { columns, rows })
  }
  for (const count of [-1, 0, 1.5, 257]) assert.throws(() => layout(count), '格数 ' + count)
})

test('晴芽 1.1.0 独立包', async t => {
  const { m, files, atlas, event, manual, autonomy } = readQingya()
  const image = i => tile(atlas, physical(m, i), m.cell)
  const base = event('pose.base')

  await t.test('离线重建两张原图和原始清单，压缩摘要取自交付字节', async () => {
    const { render } = await import('../tools/qingya/build.mjs')
    const source = readdirSync(new URL('../qingya-source/', import.meta.url))
    const sheets = 'air bud echo glide greet home land middle palm play post rest ride run splash step turn walk'.split(' ')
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

  await t.test('稀疏重建按原画顺序收格，保留倒序、重复、减弱专用格和过渡专用格', async () => {
    const { render } = await import('../tools/qingya/build.mjs')
    const subset = render({
      motion: ({ home, ride, echo }) => ({
        actions: [{ id: 'pose', frames: [echo[3], ride[7], home[0], ride[7]], reduced: echo[0], fps: 4, loop: true }],
        events: { 'pose.base': 'pose' },
        transitions: { poses: { front: 0 }, path: [ride[0]] }
      })
    })
    assert.deepEqual([subset.manifest.columns, subset.manifest.rows], [3, 2])
    assert.deepEqual(subset.manifest.actions[0].frames, [4, 2, 0, 2])
    assert.equal(subset.manifest.actions[0].reduced, 3)
    assert.deepEqual(subset.manifest.transitions.path, [1])
    for (const [i, full] of [0, 123, 130, 131, 134].entries()) {
      assert(tile(subset.atlas, i).data.equals(image(full).data), '原图集格 ' + full)
    }
    assert(tile(subset.atlas, 5).data.every(v => !v))
    assert.throws(() => render({
      motion: ({ ride }) => ({ actions: [{ id: 'discarded', frames: [ride[8]] }] })
    }), /Missing or discarded frame/)
  })

  await t.test('保留 1.0.0 的 33 段顺序、123 格完整 RGBA 和原头像', () => {
    const old = m.actions.slice(0, 33)
    assert.deepEqual(old.map(a => a.id), [
      'sit', 'stand', 'rest', 'walk', 'run', 'brake', 'balance', 'wave', 'peekaboo', 'tease',
      'glance', 'pat', 'bootTap', 'offer', 'highFive', 'withdraw', 'lift', 'hold', 'rise', 'fall',
      'unfurl', 'glide', 'soft', 'skip', 'splash', 'fold', 'canopy', 'nap', 'stretch', 'raindrop',
      'rain', 'post', 'stomp'
    ])
    assert.equal(m.cellMap, undefined)
    assert.deepEqual(new Set([...old.flatMap(frames), ...m.transitions.path]),
      new Set(Array.from({ length: 123 }, (_, i) => i)))
    const hash = createHash('sha256')
    for (let i = 0; i < 123; ++i) hash.update(image(i).data)
    assert.equal(hash.digest('hex'), '4b17afd37079bedb4df9334ba178e23e599440e2a013374abc2672fc92768874')
    assert.equal(m.sha256['portrait.png'], 'b5dded6d9a2e07e32ad90450f1e743e17e01ac5e03a9bb0206335119984cf51c')
  })

  await t.test('第 34–46 段直绑抓住、久拎、窗沿、乘窗、摇摆和三拍', () => {
    assert.equal(m.actions.length, 46)
    assert.equal(Object.keys(m.events).length, 47)
    assert.deepEqual(m.defaults, {})
    checkPlay(m, 33, [
      ['drag.catch', [13, 10, 11], [60, 60, 60], 11],
      ['drag.wait', [14, 13, 11], [60, 60, 60], 11],
      ['land.place_ledge', [100, 3, 1], [70, 55, 58], 6, 'standing'],
      ['land.catch_ledge', [127, 72], [88, 95], 6, 'folding'],
      ['ride.left', [123, 124], [75, 105], 1, 'standing'],
      ['ride.right', [123, 124], [75, 105], 1, 'standing'],
      ['ride.up', [3, 4], [75, 105], 1, 'standing'],
      ['ride.down', [125, 101, 125], [115, 70, 105], 1, 'standing'],
      ['ride.stop', [126, 101, 1], [90, 70, 80], 1, 'standing'],
      ['drag.swing', [128, 129, 130, 129], [145, 75, 155, 85], 11],
      ['echo.first', [131, 134], [85, 75], 1, 'standing'],
      ['echo.second', [132, 134], [85, 75], 1, 'standing'],
      ['echo.third', [133, 134], [85, 75], 1, 'standing']
    ])
  })

  await t.test('135 个连续实画格无重复且各留三像素透明边，末行剩余九格全空', () => {
    const logical = [...m.actions.flatMap(frames), ...(m.transitions?.path ?? [])]
    const used = new Set(logical.map(i => physical(m, i)))
    assert.deepEqual(used, new Set(Array.from({ length: 135 }, (_, i) => i)))
    assert.deepEqual([atlas.width, atlas.height, m.rows * m.columns - used.size], [3072, 3072, 9])
    const seen = new Set()
    for (let i = 0; i < m.rows * m.columns; i++) {
      const { data, width } = tile(atlas, i, m.cell)
      if (!used.has(i)) {
        assert(data.every(b => !b), '未使用的实画格 ' + i)
        continue
      }
      let solid = 0, last = -1
      for (let y = 0; y < width; y++) for (let x = 0; x < width; x++) {
        const p = (y * width + x) * 4
        const a = data[p + 3]
        if (!a && (data[p] || data[p + 1] || data[p + 2])) assert.fail('透明像素残留颜色 ' + i)
        if (a >= 128) {
          solid++
          last = y
        }
        if (a && Math.min(x, y, width - 1 - x, width - 1 - y) < 3) assert.fail('越界 ' + i)
      }
      assert(solid >= .18 * width ** 2, '实体占比 ' + i)
      if (i >= 128 && i <= 130) assert(last <= 245, '摇摆离地 ' + i)
      else if (i >= 123) assert.equal(last, m.baseline, '贴合基线 ' + i)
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

  for (const size of [96, 104]) {
    await t.test(size + ' 点下晴芽摇摆红靴跨过中央，水纹依次落在左靴、右靴和伞尖下方', () => {
      const boots = (r, g, b) => r > 140 && r > g + 80 && r > b + 60
      const water = (r, g, b) => b > 130 && b > r + 25 && g > r + 30
      function marks(i, top, color) {
        const { data, width } = cut(image(i), [0, 0, 256, 256], size / 256, 0, 0)
        const xs = []
        for (let y = Math.round(top * size / 256); y < size; y++) for (let x = 0; x < size; x++) {
          const p = 4 * (y * width + x)
          if (data[p + 3] >= 128 && color(data[p], data[p + 1], data[p + 2])) xs.push(x)
        }
        return xs
      }
      function center(xs) {
        assert(xs.length >= 20, '标记太小')
        return xs.reduce((a, b) => a + b) / xs.length
      }
      const [left, mid, right] = [128, 129, 130].map(i => center(marks(i, 175, boots)))
      assert(mid - left > 8 && right - mid > 12)
      const [first, second, third] = [131, 132, 133].map(i => center(marks(i, 235, water)))
      assert(second - first > 15 && first - third > 10)
      assert(Math.abs(first - center(marks(131, 227, boots))) < 5)
      assert(Math.abs(second - center(marks(132, 227, boots))) < 5)
      assert.equal(marks(134, 235, water).length, 0, '回弹仍有水纹')
    })
  }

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
    assert.deepEqual(autonomy.map(a => a.id), ['glance', 'raindrop', 'nap', 'stretch'])
    assert.deepEqual(['greet', 'affection', 'joke'].map(k => event('chat.' + k).id), ['wave', 'peekaboo', 'tease'])
    const apex = event('air.apex'), glide = event('air.glide')
    assert.deepEqual([duration(event('air.fall')), duration(apex), glide.loop], [167, 167, true])
    assert(glide.ms[0] > duration(apex), '顶点动画把撑伞首拍完全盖住了')
    assert(glide.frames.every(i => !apex.frames.includes(i)), '滑翔循环重新开伞')
    assert.equal(new Set(['hard', 'soft', 'glide', 'throw'].map(k => event('land.' + k))).size, 4)
    for (const key of Object.keys(bound)) {
      const a = event(key)
      if (key === 'drag.swing') assert.equal(duration(a), 460)
      else if (/^(drag\.(?!hold)|throw\.|place\.|air\.(apex|ceiling|wall)|ledge\.|travel\.turn)/.test(key)) {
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
