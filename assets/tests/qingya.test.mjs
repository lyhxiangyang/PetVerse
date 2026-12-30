import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readdirSync, readFileSync } from 'node:fs'
import { test } from 'node:test'
import { samples } from '../../tools/native-pack.mjs'
import { decode, tile } from '../tools/png.mjs'
import { cut } from '../tools/layers.mjs'
import { readSheet } from '../tools/cels.mjs'
import { sheets as originals } from '../tools/qingya/cels.mjs'
import { checkNewPoses } from './qingya-poses.mjs'
import { formatManifest } from '../tools/write-images.mjs'
import { checkArtwork, dragSquare } from './artwork.mjs'
import { auditLedgeArt } from './ledge-art.mjs'
import { checkPlay } from './play.mjs'
import { alpha, beforeVariants, ends, physical, readQingya, touch } from './qingya.mjs'

const duration = action => ends(action).at(-1)
const frames = action => [...action.frames, action.reduced]
const parts = ['sprout', 'face', 'umbrella', 'boots'].map(name => 'touch.part.' + name)

test('晴芽图集支持 1 到 256 格，末格落在最后一行且填充计入格数上限', async () => {
  const { layout } = await import('../tools/qingya/build.mjs')
  for (let count = 1; count <= 256; count++) {
    const { columns, rows } = layout(count)
    assert(Number.isInteger(columns) && columns > 0 && columns * rows <= 256, '布局 ' + count)
    assert.equal(Math.floor((count - 1) / columns), rows - 1, '末格 ' + count)
  }
  for (const [count, columns, rows] of [[1, 1, 1], [123, 12, 11], [135, 12, 12], [175, 14, 13],
    [202, 14, 15], [214, 14, 16], [220, 14, 16], [251, 16, 16], [256, 16, 16]]) {
    assert.deepEqual(layout(count), { columns, rows })
  }
  for (const count of [-1, 0, 1.5, 257]) assert.throws(() => layout(count), '格数 ' + count)
})

test('晴芽 1.6.0 独立包', async t => {
  const { m, files, atlas, event, variants, manual, autonomy } = readQingya()
  const image = i => tile(atlas, physical(m, i), m.cell)
  const base = event('pose.base')

  await t.test('离线重建两张原图和原始清单，压缩摘要取自交付字节', async () => {
    const { render } = await import('../tools/qingya/build.mjs')
    const source = readdirSync(new URL('../qingya-source/', import.meta.url))
    const sheets = [
      'air', 'bud', 'echo', 'glide', 'greet', 'home', 'land', 'middle', 'palm', 'play', 'post', 'rest',
      'ride', 'run', 'splash', 'step', 'turn', 'walk', 'qingya-breeze', 'qingya-hook-high', 'qingya-wall',
      'qingya-hook', 'qingya-roll', 'qingya-sparks', 'qingya-hide', 'qingya-fishing', 'qingya-bridge',
      'qingya-drop', 'qingya-welcome', 'qingya-bubble'
    ]
    assert.deepEqual(source.filter(name => name !== 'prompts.md').sort(), sheets.map(name => name + '.png').sort())
    const notes = readFileSync(new URL('../qingya-source/prompts.md', import.meta.url), 'utf8')
    for (const name of sheets) assert(notes.includes('](' + name + '.png)'), '缺少原画记录 ' + name)
    const rebuilt = render()
    const portrait = decode(files['portrait.png'])
    assert.deepEqual([portrait.width, portrait.height], [512, 512])
    assert(rebuilt.portrait.data.equals(portrait.data), 'portrait.png')
    assert(rebuilt.atlas.data.equals(atlas.data), 'atlas.png')
    // inspectImages already verified both file digests. zlib output can vary by platform.
    const expected = formatManifest({ ...rebuilt.manifest, sha256: m.sha256 })
    assert(files['manifest.json'].equals(Buffer.from(expected)), 'manifest.json')
    assert.equal(createHash('sha256').update(files['manifest.json']).digest('hex'),
      '54ec92f5d02b6ed077aa0991de068b9301280a6b2397f1e3b99fd41f4e2276a2')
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

  await t.test('探头、挂顶源图必须刚好贴到指定边，禁止预翻、裁去指尖或靠错边', () => {
    const source = new URL('../qingya-source/', import.meta.url)
    const sheet = originals.find(s => s.name === 'qingya-hook-high')
    const frame = (i, changes) => readSheet(source, { ...sheet, ...changes }).frame(i)
    for (const [i, side] of [[0, 'left'], [3, 'top']]) {
      assert.equal(sheet.contact[i], side)
      assert(frame(i, {}).data.equals(image(141 + i).data))
      assert.throws(() => frame(i, { contact: [] }), /exceeds gutter/)
      assert.throws(() => frame(i, { contact: { [i]: side === 'left' ? 'top' : 'left' } }), /exceeds gutter/)
      assert.throws(() => frame(i, { mirror: [i] }), /invalid contact/)
      for (const delta of [-1, 1]) {
        const anchors = structuredClone(sheet.anchors)
        anchors[i][side === 'left' ? 2 : 3] += delta
        assert.throws(() => frame(i, { anchors }), /exceeds gutter/)
      }
    }
    assert.throws(() => frame(6, {}), /discarded anchor/)
    assert.throws(() => frame(0, { edges: [0, 418, 418, 1254] }), /invalid cuts/)
    assert.throws(() => frame(0, { xEdges: [0, 418, 836, 1253] }), /invalid cuts/)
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

  await t.test('保留 1.1.0 的 135 格 RGBA 和前 46 段，只有急刹和上升改拍', () => {
    const hash = createHash('sha256')
    for (let i = 0; i < 135; ++i) hash.update(image(i).data)
    assert.equal(hash.digest('hex'), '25e6006af834eb96b95fba662271d23ece85488146a372e9b027f88202d8575c')
    const original = beforeVariants(m).actions.slice(0, 46).filter((_, i) => i !== 5 && i !== 18)
    assert.equal(createHash('sha256').update(JSON.stringify(original)).digest('hex'),
      '789018680eeee782e070eb684b1719680e70d7989586187688956e1b7228ca6e')
    assert.deepEqual(m.actions[5], { id: 'brake', frames: [99, 13], ms: [40, 40], reduced: 15 })
    assert.deepEqual(m.actions[18], { id: 'rise', frames: [16, 17], ms: [120, 130], reduced: 17 })
  })

  await t.test('晴芽锁定 0.12–0.14 的旧格、头像、窗沿编排及接龙、重逢、应答节拍', () => {
    auditLedgeArt(m, image)
    assert.equal(createHash('sha256').update(decode(files['portrait.png']).data).digest('hex'),
      'a7efb36768d5916a9e3e804332d97ed96916cdc0d365a8fecb4b4eb1542265b4')
  })

  await t.test('第 34–46 段直绑抓住、久拎、窗沿、乘窗、摇摆和三拍', () => {
    assert.equal(m.actions.length, 97)
    assert.equal(Object.keys(m.events).length, 104)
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

  await t.test('220 张实画无重复，仅指定接触边可贴边，末行剩余四格全空', () => {
    const actionsOnly = new Set(m.actions.flatMap(frames))
    assert.equal(actionsOnly.size, 219)
    assert.deepEqual(m.transitions.path.filter(i => !actionsOnly.has(i)), [96])
    const logical = [...actionsOnly, ...m.transitions.path]
    const used = new Set(logical.map(i => physical(m, i)))
    assert.deepEqual(used, new Set(Array.from({ length: 220 }, (_, i) => i)))
    assert.deepEqual([atlas.width, atlas.height, m.rows * m.columns - used.size], [3584, 4096, 4])
    const seen = new Set()
    for (let i = 0; i < m.rows * m.columns; i++) {
      const { data, width } = tile(atlas, i, m.cell)
      if (!used.has(i)) {
        assert(data.every(b => !b), '未使用的实画格 ' + i)
        continue
      }
      const wall = (i >= 141 && i <= 143) || (i >= 147 && i <= 154)
      const hook = i >= 144 && i <= 146
      let solid = 0, last = -1, contact = 0
      for (let y = 0; y < width; y++) for (let x = 0; x < width; x++) {
        const p = (y * width + x) * 4
        const a = data[p + 3]
        if (!a && (data[p] || data[p + 1] || data[p + 2])) assert.fail('透明像素残留颜色 ' + i)
        if (a >= 128) {
          solid++
          last = y
        }
        if (a >= 128 && ((wall && x === 0) || (hook && y === 0))) ++contact
        if (a && Math.min(wall ? width : x, hook ? width : y, width - 1 - x, width - 1 - y) < 3) {
          assert.fail('非接触边越界 ' + [i, x, y])
        }
      }
      assert(solid >= .18 * width ** 2, '实体占比 ' + i)
      if (wall || hook) assert(contact > 0, '没有贴边 ' + i)
      const airborne = (i >= 128 && i <= 130) || (i >= 141 && i <= 154) ||
        [136, 156, 173, 197, 198, 199].includes(i)
      if (airborne) assert(last <= 245, '离地 ' + i)
      else if (i >= 123) assert.equal(last, m.baseline, '贴合基线 ' + i)
      seen.add(createHash('sha256').update(data).digest('hex'))
    }
    assert.equal(seen.size, used.size, '重复或缺失物理格')
  })

  await t.test('每个动作都有稳定的 20 点拖动区，坐姿和站姿靴底贴合基线', () => {
    checkArtwork(m, image)
    for (const a of m.actions) {
      assert(Number.isInteger(a.reduced), a.id)
      const images = [...new Set(frames(a))].map(image)
      for (const size of [96, 104]) assert(dragSquare(images, size, 20, 128), a.id + ' ' + size)
      if (a === base || a === event('pose.stand')) for (const { data } of images) {
        const last = data.findLastIndex((value, i) => i % 4 === 3 && value >= 128)
        assert.equal(Math.floor(last / (4 * m.cell)), m.baseline, a.id)
      }
    }
  })

  for (const size of [96, 104]) {
    await t.test(size + ' 点下晴芽手指和伞钩贴边，翻滚倒立、星雨和跳起均可见', () => {
      checkNewPoses(size, event, image)
    })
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
      assert(Object.hasOwn(m.events, key), key)
    }
    assert.deepEqual(autonomy.map(a => a.id), [
      'glance', 'raindrop', 'canopy', 'nap', 'stomp', 'idle.tidy', 'stretch', 'idle.roll', 'wave', 'post', 'idle.surprise'
    ])
    assert.deepEqual(['greet', 'affection', 'joke'].map(k => event('chat.' + k).id), ['wave', 'peekaboo', 'tease'])
    const apex = event('air.apex'), glide = event('air.glide')
    assert.deepEqual([duration(event('air.fall')), duration(apex), glide.loop], [167, 167, true])
    assert(glide.ms[0] > duration(apex), '顶点动画把撑伞首拍完全盖住了')
    assert(glide.frames.every(i => !apex.frames.includes(i)), '滑翔循环重新开伞')
    assert.equal(new Set(['hard', 'soft', 'glide', 'throw'].map(k => event('land.' + k))).size, 4)
    for (const key of Object.keys(bound)) for (const a of variants(key)) {
      if (key === 'drag.swing') assert.equal(duration(a), 460)
      else if (/^(drag\.(?!hold)|throw\.|place\.|air\.(apex|ceiling|wall)|ledge\.(lost|blocked|adjust)|travel\.turn)/.test(key)) {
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
