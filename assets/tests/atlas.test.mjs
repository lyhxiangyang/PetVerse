import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import fs, { readdirSync, readFileSync } from 'node:fs'
import { test } from 'node:test'
import { decode, surface, tile } from '../tools/png.mjs'
import { finalize, render } from '../tools/pack.mjs'
import { formatManifest } from '../tools/write-images.mjs'
import { newActions } from '../tools/curiosity.mjs'
import { cut } from '../tools/layers.mjs'
import { performances } from '../tools/performances.mjs'
import { checkArtwork, dragSquare } from './artwork.mjs'
import { auditLedgeArt } from './ledge-art.mjs'
import { checkPlay } from './play.mjs'
import './grid.test.mjs'
import './author.test.mjs'
import './pack-info.mjs'
import './proactive.test.mjs'
import './qingya.test.mjs'

const dir = new URL('../starmoon/', import.meta.url)
const read = name => readFileSync(new URL(name, dir))
const sha256 = data => createHash('sha256').update(data).digest('hex')
const manifest = JSON.parse(read('manifest.json'))
const speech = JSON.parse(readFileSync(new URL('../../libs/pet-core/src/speech/zh-CN.json', import.meta.url)))
const atlas = decode(read('atlas.png'))
const portrait = decode(read('portrait.png'))
const frames = manifest.cellMap.map(index => tile(atlas, index))

test('星月 schema 7 原 32 段顺序不变，仅上抛与失撑改两拍，举爪与接掌分段', () => {
  const { schema, packId, version, cell, columns, rows, baseline, facing, hit, actions } = manifest
  assert.deepEqual([schema, packId, version, cell, columns, rows, baseline, facing, hit],
    [7, 'fb6c7cf4-b606-4283-8bf0-b0661dcdba05', '0.14.0', 256, 16, 16, 250, 'right', 'alpha'])
  assert.deepEqual([manifest.displayName, manifest.defaultName], ['星月龙猫', '星月'])
  assert.equal(actions.length, 86)
  assert.deepEqual(Object.keys(manifest).sort(), ['schema', 'packId', 'version', 'displayName', 'defaultName',
    'cell', 'columns', 'rows', 'baseline', 'facing', 'hit', 'sha256', 'cellMap', 'transitions', 'actions',
    'zones', 'reactions', 'events', 'defaults', 'manual', 'chains'].sort())
  const pat = [18, 18, 19, 19, 20, 20, 21, 21, 21, 21, 22, 22, 23, 23, 24, 24, 24]
  const raise = [135, 136, 137, 138, 139, 140, 139, 138, 137, 136, 135]
  const range = (first, length) => Array.from({ length }, (_, i) => first + i)
  const expected = [
    [1, 'idle.stand', range(0, 4), 4, true, 0, 'side'],
    [2, 'touch.swat', range(4, 4), 10, false, 6, 'tuck'],
    [3, 'walk.edge', range(8, 10), 24, true, 8, 'side'],
    [4, 'touch.pat', pat, 24, false, 21, 'side'],
    [5, 'drag.hold', range(25, 5), 24, true, 25, 'front'],
    [6, 'fall', range(30, 4), 24, true, 30, 'front'],
    [7, 'h.glide', range(34, 8), 24, true, 37, 'front'],
    [8, 'land', range(42, 4), [42, 42, 41, 58], false, 46, 'side'],
    [9, 'idle.look', range(47, 8), 8, false, 47, 'tuck'],
    [10, 'h.starplay', range(55, 8), 8, false, 55, 'low'],
    [11, 'idle.rest', range(63, 8), 4, false, 63, 'flat'],
    [12, 'edge.peek', range(71, 8), 4, true, 71, 'front'],
    [13, 'edge.climb', range(79, 8), 12, true, 79, 'front'],
    [14, 'edge.hang', range(87, 8), 6, true, 87, 'front'],
    [15, 'idle.front', range(95, 8), 4, true, 95, 'front'],
    [16, 'idle.loaf', range(103, 8), 4, true, 103, 'flat'],
    [17, 'touch.hover', range(111, 8), 8, false, 111, 'front'],
    [18, 'run.edge', range(119, 8), 24, true, 119, 'side'],
    [19, 'h.pounce', range(127, 8), 8, false, 127, 'flat'],
    [20, 'touch.highfive', raise, [84, 83, 83, 84, 83, 2883, 84, 83, 83, 84, 83], false, 140, 'front'],
    [21, 'touch.answer', range(141, 6), 12, false, 140, 'front'],
    [22, 'idle.wash', range(147, 12), 8, false, 153, 'front'],
    [23, 'idle.yawn', range(159, 12), 8, false, 165, 'front'],
    [24, 'play.roll', range(171, 12), 8, false, 177, 'front'],
    [25, 'h.flutter', range(183, 12), 12, false, 189, 'front'],
    [26, 'h.sneeze', range(195, 12), 12, false, 201, 'front'],
    [27, 'catch.tuck', [32, 30, 28], [50, 60, 50], false, 28, 'front'],
    [28, 'held.flap', [186, 187, 188], [55, 65, 60], false, 187, 'front'],
    [29, 'launch', [34, 36], [32, 32], false, 34, 'front'],
    [30, 'land.deep', [43, 44, 45], [89, 40, 54], false, 46, 'side'],
    [31, 'land.light', [44, 45], [75, 108], false, 46, 'side'],
    [32, 'slip', [190, 192], [40, 40], false, 190, 'front']
  ]
  assert.deepEqual(actions.slice(0, 32).map((a, index) => {
    assert.notEqual('fps' in a, 'ms' in a, a.id)
    assert(!('legacyAction' in a))
    return [index + 1, a.id, a.frames, a.fps ?? a.ms, a.loop, a.reduced, a.pose]
  }), expected)
  assert.deepEqual(actions.find(a => a.id === 'run.edge').gait.startOrder, [0, 3, 1, 4, 5])
  const offer = actions[19]
  assert.deepEqual(actions.filter(a => 'acceptWindowMs' in a), [offer])
  assert.deepEqual(offer.acceptWindowMs, [417, 3300])
  const start = offer.ms.slice(0, 5).reduce((a, b) => a + b)
  assert.deepEqual([start, start + offer.ms[5]], offer.acceptWindowMs)
  assert.equal(offer.ms.reduce((a, b) => a + b), 3717)
})

test('六种反应首拍可辨，空中反应不超过 180 ms，轻重落地在原 183 ms 收势', () => {
  const { actions, events, defaults, cellMap } = manifest
  const reaction = ['drag.catch', 'drag.wait', 'throw.up', 'land.hard', 'land.soft', 'ledge.lost']
  assert.deepEqual(reaction.map(key => events[key]), actions.slice(26, 32).map(a => a.id))
  assert.deepEqual(defaults, {})
  assert.equal(events['air.rise'], 'air.rise')
  const clip = key => actions.find(a => a.id === (events[key] ?? defaults[key]))
  const starts = new Set()
  const targets = {
    'drag.catch': [120, 125], 'drag.wait': [98, 65], 'throw.up': [105, 80],
    'land.hard': [137, 140], 'land.soft': [137, 140], 'ledge.lost': [98, 76]
  }
  for (const key of reaction) {
    const main = key.startsWith('land.') ? 'land' : key.startsWith('drag.') ? 'drag.hold' :
      key === 'throw.up' ? 'air.rise' : 'air.fall'
    const { frames: [first], ms, pose } = clip(key)
    assert.notEqual(cellMap[first], cellMap[clip(main).frames[0]], key)
    starts.add(sha256(frames[first].data))
    const [x, y] = targets[key]
    for (const frame of clip(key).frames) {
      assert.equal(landmark(frame, x, y, x + 60, y + 60, () => true).count, 3600, key + ' ' + frame)
    }
    const end = ms.reduce((sum, n) => sum + n)
    if (main === 'land') {
      assert.equal(end, 183)
      assert.equal(pose, clip(main).pose)
    } else assert(end <= 180)
  }
  assert.equal(starts.size, 6)
})

test('星月第 33–43 段直绑窗沿、乘窗、摇摆和三拍，轻放复用起身格', () => {
  assert.equal(Object.keys(manifest.events).length, 104)
  checkPlay(manifest, 32, [
    ['land.place_ledge', [213, 214, 0], [70, 55, 58], 46, 'side'],
    ['land.catch_ledge', [219, 42, 45], [70, 55, 58], 46, 'side'],
    ['ride.left', [215, 216], [75, 105], 0, 'side'],
    ['ride.right', [215, 216], [75, 105], 0, 'side'],
    ['ride.up', [42, 43], [75, 105], 0, 'side'],
    ['ride.down', [217, 45, 217], [115, 70, 105], 0, 'side'],
    ['ride.stop', [218, 44, 0], [90, 70, 80], 0, 'side'],
    ['drag.swing', [220, 25, 221, 25], [145, 75, 155, 85], 25, 'front'],
    ['echo.first', [222, 225], [85, 75], 95, 'front'],
    ['echo.second', [223, 225], [85, 75], 95, 'front'],
    ['echo.third', [224, 225], [85, 75], 95, 'front']
  ])
  const targets = [[108, 118], [90, 120], [132, 128], [132, 128], [128, 136], [108, 75],
    [94, 133], [120, 40], [73, 55], [87, 63], [73, 45]]
  for (const [i, a] of manifest.actions.slice(32, 43).entries()) {
    const [x, y] = targets[i]
    for (const frame of a.frames) {
      assert.equal(landmark(frame, x, y, x + 60, y + 60, () => true).count, 3600, a.id + ' ' + frame)
    }
  }
})

test('正坐、趴卧、起身与折返的路径使用逻辑格，快捷衔接使用路径下标', () => {
  assert.deepEqual(manifest.transitions, {
    path: [210, 209, 208, 207, 211, 212, 213, 214],
    poses: { flat: 0, low: 2, front: 4, tuck: 7, side: 8 },
    boundary: [{ pose: 'low', toward: 'flat', at: 3 }],
    cuts: [
      { from: 'flat', to: 'side', limit: 2, indices: [1, 6] },
      { from: 'flat', to: 'tuck', limit: 4, indices: [1, 2, 5, 6] },
      { from: 'flat', to: 'side', limit: 4, indices: [1, 2, 5, 7] }
    ],
    turnIndices: [7, 6, 5]
  })
  for (const [index, a] of manifest.actions.entries()) {
    const n = index + 1
    const auto = [9, 10, 11, 19].includes(n) ? { limit: 4, fps: 48 } :
      n >= 22 && n <= 26 ? { limit: n < 25 ? 2 : 1, fps: 24 } : undefined
    assert.deepEqual(a.autoJoin, auto, a.id)
    assert.deepEqual(a.manualJoin, [22, 23].includes(n) ? { limit: 2, fps: 24 } : undefined, a.id)
  }
})

test('正面与趴卧按动作分区，通用摸摸有心形，点鼻脸打星星喷嚏并闪星', () => {
  const { actions, events, zones, manual, reactions } = manifest
  assert.deepEqual(actions.filter(a => a.zones).map(a => [a.id, a.zones]),
    [['idle.front', 'front'], ['idle.loaf', 'loaf'], ['touch.hover', 'front']])
  assert.deepEqual(Object.keys(zones).sort(), ['front', 'loaf'])
  assert.deepEqual(['base', 'rest', 'stand'].map(id => events['pose.' + id]),
    ['idle.front', 'idle.loaf', 'idle.stand'])
  assert.deepEqual(reactions, {
    love: { clip: 'touch.pat', fx: 'heart' }, sparkle: { clip: 'h.sneeze', fx: 'spark' }
  })
  assert.deepEqual(Object.entries(events).filter(([, value]) => typeof value !== 'string'), [
    ['touch.pat', { reaction: 'love' }], ['touch.part.face', { reaction: 'sparkle' }]
  ])
  assert.deepEqual(['belly', 'wing', 'paw'].map(id => events['touch.part.' + id]),
    ['play.roll', 'h.flutter', 'touch.swat'])
  for (const [group, parts] of [['front', ['face', 'wing', 'wing', 'paw', 'paw', 'belly']],
    ['loaf', ['paw', 'wing', 'wing', 'face']]]) {
    assert.deepEqual(zones[group].map(r => r.part), parts)
    // Every rectangle still intersects opaque pixels on every assigned frame.
    for (const action of actions.filter(a => a.zones === group)) {
      for (const i of action.frames) for (const { rect, part } of zones[group]) {
        const box = rect.map((v, k) => k < 2 ? Math.ceil(256 * v) : Math.floor(256 * v))
        assert(landmark(i, ...box, () => true).count > 0, part + ' on tile ' + i)
      }
    }
  }
  const at = (x, y) => zones.front.find(({ rect: [l, t, r, b] }) => l <= x && x < r && t <= y && y < b)
  assert.equal(at(.43, .42).part, 'face')
  assert.equal(at(.32, .72), undefined, '扩展动作示例保留通用摸摸区')
  for (const i of actions.find(a => a.id === events['pose.base']).frames) {
    for (const [x, y] of [[.43, .42], [.32, .72]]) {
      assert(alpha(frames[i], Math.floor(x * 256), Math.floor(y * 256)) >= 8)
    }
  }
  assert.deepEqual([events['invite.offer'], events['invite.hit']], ['touch.highfive', 'touch.answer'])
  assert.equal(speech.inviteLabel, '击掌')
  assert.deepEqual(manual, [
    { name: '洗脸', clip: 'idle.wash' }, { name: '伸懒腰', clip: 'idle.yawn' },
    { name: '打滚', clip: 'play.roll' }, { name: '扇翅膀', clip: 'h.flutter' },
    { name: '星星喷嚏', clip: 'h.sneeze' }
  ])
})

test('九项自主节目仅绑定表现，重逢、聊天开场及三种回应只用短时单次动作', () => {
  const { actions, events } = manifest
  const bindings = prefix => Object.fromEntries(Object.entries(events).filter(([key]) => key.startsWith(prefix)))
  assert.deepEqual(bindings('idle.'), {
    'idle.look': 'idle.look', 'idle.play': 'h.starplay', 'idle.rest': 'idle.rest', 'idle.hop': 'h.pounce',
    'idle.tidy': 'idle.wash', 'idle.stretch': 'idle.yawn', 'idle.roll': 'play.roll',
    'idle.wave': 'h.flutter', 'idle.surprise': 'h.sneeze'
  })
  assert.deepEqual(bindings('reunion.'), { 'reunion.calm': 'reunion.calm', 'reunion.play': 'reunion.play' })
  assert.deepEqual(bindings('chat.'), {
    'chat.open': 'chat.open', 'chat.greet': 'touch.pat', 'chat.affection': 'touch.pat', 'chat.joke': 'touch.swat'
  })
  for (const id of Object.values({ ...bindings('reunion.'), ...bindings('chat.') })) {
    const clip = actions.find(a => a.id === id)
    assert.ok(clip && !clip.loop, id)
    assert.ok(![events['invite.offer'], events['invite.hit']].includes(id), id)
    const ms = clip.ms ? clip.ms.reduce((sum, n) => sum + n, 0) : 1000 * clip.frames.length / clip.fps
    assert.ok(ms > 0 && ms <= 2000, id)
  }
})

test('框架提供欢迎和三组十二句，无昵称占位或包内手势指令', () => {
  assert.equal(speech.welcome, '你来啦！这朵云，咱俩坐正好。')
  const { greet, affection, joke } = speech.replies
  assert.deepEqual(Object.keys(speech.replies).sort(), ['affection', 'greet', 'joke'])
  const lines = [...greet, ...affection, ...joke]
  for (const reply of lines) {
    assert.deepEqual(Object.keys(reply).sort(), ['bubble', 'text'])
    assert.doesNotMatch(reply.text, /[{}]/)
  }
  assert.equal(sha256(lines.map(r => r.text).join('\n')), 'dd68c8ba51e367be57475e93438333466901d4dceee612139ea1872d20d1f32e')
})

test('欢迎语和十二句回复逐句指定气泡，每种外观至少出现两次', () => {
  const { welcomeBubble, replies } = speech
  assert.equal(welcomeBubble, 'cloud')
  const groups = ['greet', 'affection', 'joke'].map(key => replies[key].map(line => line.bubble))
  assert.deepEqual(groups, [
    ['cloud', 'mist', 'burst', 'night'],
    ['ears', 'mist', 'note', 'ears'],
    ['burst', 'note', 'burst', 'night'],
  ])
  const all = [welcomeBubble, ...groups.flat()]
  for (const style of new Set(all)) assert.ok(all.filter(name => name === style).length >= 2, style)
})

test('运行时只有三件套，图集为带校验的 16 × 16 格 sRGB RGBA8', () => {
  assert.deepEqual(readdirSync(dir).sort(), ['atlas.png', 'manifest.json', 'portrait.png'])
  assert.deepEqual([atlas.width, atlas.height, atlas.data.length], [4096, 4096, 4096 * 4096 * 4])
  assert.deepEqual([portrait.width, portrait.height], [512, 512])
  assert.deepEqual(manifest.sha256, { 'atlas.png': sha256(read('atlas.png')), 'portrait.png': sha256(read('portrait.png')) })
  assert.equal(read('manifest.json').includes(13), false, 'manifest must stay LF on every platform')
  const damaged = read('atlas.png')
  damaged[Math.floor(damaged.length / 2)] ^= 1
  assert.throws(() => decode(damaged), /CRC/)
})

test('沿用 261 个逻辑格，追加星尾托泡，256 张实画无重复', () => {
  const { actions, events, defaults, reactions, manual } = manifest
  const bound = Object.values(events).map(value => typeof value === 'string' ? value : reactions[value.reaction].clip)
  const ids = new Set([...bound, ...Object.values(defaults), ...manual.map(a => a.clip)])
  assert.deepEqual(ids, new Set(actions.map(a => a.id)), '每个动作都有来源')
  const used = clips => clips.flatMap(a => [...a.frames, a.reduced])
  const old = new Set(used(actions.slice(0, 32)))
  assert.deepEqual([...old].sort((a, b) => a - b), Array.from({ length: 207 }, (_, i) => i))
  const actionsOnly = new Set(used(actions))
  assert.equal(actionsOnly.size, 258)
  assert.equal(new Set([...actionsOnly].map(i => manifest.cellMap[i])).size, 252)
  assert.deepEqual([...frames.keys()].filter(i => !actionsOnly.has(i)), [207, 208, 209, 210])
  const all = new Set([...actionsOnly, ...manifest.transitions.path])
  assert.deepEqual(all, new Set(frames.keys()))
  let next = 0
  const expected = Array.from({ length: 215 }, (_, i) => {
    if (i === 46) return 0
    if ([146, 158, 170, 182, 194].includes(i)) return 94
    return next++
  })
  assert.equal(next, 209)
  assert.deepEqual(manifest.cellMap.slice(0, 215), expected)
  assert.deepEqual(manifest.cellMap.slice(215), Array.from({ length: 47 }, (_, i) => 209 + i))
  assert.equal(frames.length, 262)
  assert.equal(atlas.width * atlas.height / 256 ** 2, 256)
  const digests = new Set()
  for (let i = 0; i < 256; ++i) {
    const { data } = tile(atlas, i)
    assert(data.some((a, p) => p % 4 === 3 && a === 255))
    digests.add(sha256(data))
  }
  assert.equal(digests.size, 256)
})

test('保留 b1a0a8f 逻辑格 0…134、151…230 的完整 RGBA 和原头像文件', () => {
  // Hash the old tiles in logical order, independently of atlas geometry
  // or PNG compression. Verification needs no Git history or retired art.
  const hash = createHash('sha256')
  for (const frame of frames.slice(0, 215)) hash.update(frame.data)
  assert.equal(hash.digest('hex'), '2f2fc4ed6c3f1d84a0d6e74f94ae799c234723eea1dd1a3d9551302f3ba0750f')
  const previous = createHash('sha256')
  for (const frame of frames.slice(0, 226)) previous.update(frame.data)
  assert.equal(previous.digest('hex'), '8bd5210e48486bca6a18f3a0cc90e784b25d67c3796436a83b891bd55226812c')
  assert.equal(sha256(read('portrait.png')), '0dd1c4467a08ffde6037965d16514fc25a912521c616a78f0294d4aa2f7d1a72')
  assert.equal(sha256(portrait.data), 'a5a406c03aa52fb926f463405cdfee0a83844db5bcac519380a8d7f18acf67a3')
})

test('星月锁定 0.12–0.14 的旧格、窗沿编排、接龙与重逢节拍', () => {
  auditLedgeArt(manifest, i => frames[i])
})

test('星月全包在两种尺寸下可辨，新增片段含代表格都留 60 像素实心拖动区', () => {
  checkArtwork(manifest, i => frames[i])
  for (let i = 226; i <= 231; ++i) {
    assert.equal(landmark(i, 135, 87, 196, 148, () => true).count, 61 * 61, '升空共用拖区 ' + i)
  }
  for (const kind of ['fly', 'hop']) {
    const ready = manifest.actions.find(a => a.id === 'roam.' + kind + '.ready')
    assert.deepEqual(ready.frames.slice(0, 5), [211, 212, 213, 214, 0])
    assert.equal(ready.ms.slice(0, 5).reduce((sum, ms) => sum + ms), 270)
  }
  for (const action of manifest.actions.slice(43)) {
    const indices = new Set([...action.frames, action.reduced])
    assert(dragSquare([...indices].map(i => frames[i]), 256, 60, 255), action.id)
  }
})

test('near-opaque interiors become solid without changing RGB or fine alpha', () => {
  const image = surface(4, 1)
  image.data.set([24, 90, 82, 7, 39, 20, 7, 249, 94, 34, 121, 250, 242, 161, 87, 253])
  finalize(image, 'swatch')
  assert.deepEqual([...image.data], [24, 90, 82, 7, 39, 20, 7, 249, 94, 34, 121, 255, 242, 161, 87, 255])
  assert.throws(() => finalize(surface(256, 256), 'missing'), /opaque/)
})

// Count a destination pixel only if its entire box footprint was solid.
// This is a conservative estimate, independent of each OS resampling kernel.
function solidAtSize({ width, data }, size) {
  let solid = 0
  const scale = width / size
  for (let j = 0; j < size; j++) {
    scan: for (let i = 0; i < size; i++) {
      for (let y = Math.floor(j * scale); y < (j + 1) * scale; y++) {
        for (let x = Math.floor(i * scale); x < (i + 1) * scale; x++) {
          if (data[4 * (y * width + x) + 3] !== 255) continue scan
        }
      }
      solid++
    }
  }
  return solid
}

test('all sprites retain free-edge padding, soft fur and opaque area at 96 and 104 px', () => {
  for (const [i, im] of [...frames, portrait].entries()) {
    const tag = i === frames.length ? 'portrait' : 'tile ' + i
    const leftEdge = i >= 71 && i < 87
    const topEdge = i >= 87 && i < 95
    const minArea = i >= 71 && i < 79 ? .13 : .25
    const { width, height, data } = im
    let solid = 0, soft = 0, margin = width
    for (let p = 0; p < data.length; p += 4) {
      const a = data[p + 3]
      if (!a) {
        if (data[p] || data[p+1] || data[p+2]) assert.fail(tag + ' hidden RGB')
        continue
      }
      if (a === 255) solid++
      else if (a >= 250) assert.fail(tag + ' unnormalized interior')
      else if (a >= 16 && a <= 240) soft++
      const x = p / 4 % width, y = Math.floor(p / 4 / width)
      margin = Math.min(margin, leftEdge ? width : x, topEdge ? height : y, width - 1 - x, height - 1 - y)
    }
    assert(margin >= 3, tag + ' spills into the gutter')
    assert(solid >= minArea * width * height, tag + ' insufficient solid core')
    assert(soft > width, tag + ' lost fur alpha')
    for (const size of [96, 104]) {
      assert(solidAtSize(im, size) > minArea * size * size, tag + ' too transparent at ' + size)
    }
  }
})

function alpha(frame, x, y) {
  return frame.data[(256 * y + x) * 4 + 3]
}

function pawCenter(frame, left, right) {
  let weight = 0, total = 0
  for (let y = 248; y <= 250; ++y) for (let x = left; x < right; ++x) {
    const a = alpha(frame, x, y)
    total += x * a
    weight += a
  }
  assert(weight > 10 * 255, 'missing paw contact')
  return total / weight
}

test('grounded feet meet y=250, airborne frames clear it, recovery meets idle without a jump', () => {
  for (const [i, frame] of frames.entries()) {
    const airborne = [121, 125, 126, 130, 131, 220, 221].includes(i) || (i >= 186 && i <= 192) ||
      (i >= 226 && i <= 230) || (i >= 254 && i <= 256)
    const ground = i < 25 || (i >= 42 && i < 71) || (i >= 95 && !airborne)
    let last = 255
    while (last && !Array.from({ length: 256 }, (_, x) => alpha(frame, x, last)).some(a => a >= 128)) last--
    if (ground) assert.equal(last, 250, 'tile ' + i)
    else assert(last <= 245, 'tile ' + i + ' grazes the ground')
    if (i < 4 || (i >= 18 && i < 25) || (i >= 42 && i < 47)) {
      assert(Math.abs(pawCenter(frame, 130, 181) - 157) < 1.5, 'sliding paw on tile ' + i)
    }
    if (i < 47 || i >= 95) assert.equal(alpha(frame, 128, 150), 255, 'missing torso on tile ' + i)
  }
  assert(frames[46].data.equals(frames[0].data))
})

test('new poses retain a solid 60 px drag target throughout each action', () => {
  // At 96 pt this leaves a stable 22.5 pt square, including the hidden pose.
  for (const [start, left, top, count = 8] of [[4, 100, 135, 4], [47, 121, 102], [55, 85, 90], [63, 123, 165],
    [71, 5, 94], [79, 30, 45], [87, 97, 55], [95, 96, 91], [103, 95, 158],
    [111, 96, 91], [119, 128, 113], [127, 84, 149],
    [135, 95, 143, 12], [147, 95, 142, 12], [159, 92, 150, 12], [171, 92, 162, 12],
    [183, 98, 98, 12], [195, 101, 133, 12]]) {
    for (let i = start; i < start + count; ++i) {
      for (let y = top; y < top + 60; ++y) for (let x = left; x < left + 60; ++x) {
        assert.equal(alpha(frames[i], x, y), 255, 'drag target on tile ' + i)
      }
    }
  }
})

test('only the intended gold sparkles and toy are detached from the new silhouettes', () => {
  for (let i = 4; i < frames.length; i++) {
    if (i >= 8 && i < 47) continue
    const { data } = frames[i]
    const visible = new Set()
    for (let p = 0; p < 256 * 256; p++) if (data[4*p + 3]) visible.add(p)
    let bodies = 0
    while (visible.size) {
      const first = visible.values().next().value
      const stack = [first]
      visible.delete(first)
      let size = 0, gold = true, core = false
      while (stack.length) {
        const p = stack.pop(), x = p % 256, y = p >> 8
        size++
        gold &&= data[4*p] > data[4*p + 2]
        core ||= data[4*p + 3] === 255
        for (let v = y-1; v <= y+1; v++) for (let u = x-1; u <= x+1; u++) {
          if (u >= 0 && u < 256 && visible.delete(256*v + u)) stack.push(256*v + u)
        }
      }
      if (size > 8000) bodies++
      else {
        const x = first % 256, y = first >> 8
        const tap = i >= 58 && i <= 60 && x > 190 && y < 110
        const hang = i >= 87 && i < 95 && (x < 45 || x > 205) && y < 50
        const pounce = i === 128 && x > 221 && y >= 139 && y < 171 && size > 400 && size < 550
        assert((tap || hang || pounce) && size >= 9 && gold && core, 'stray pixels on tile ' + i)
      }
    }
    assert.equal(bodies, 1, 'disconnected body on tile ' + i)
  }
})

function contacts(im, from, to, top = false) {
  let count = 0
  for (let n = from; n < to; ++n) {
    if ((top ? alpha(im, n, 0) : alpha(im, 0, n)) === 255) ++count
  }
  return count
}

test('peek exposes the face from x=0, then hides again with the far side clear', () => {
  const reach = frames.slice(71, 79).map(im => {
    assert(contacts(im, 0, 256) >= 75)
    let right = 0
    for (let y = 0; y < 256; ++y) for (let x = right; x < 256; ++x) {
      if (alpha(im, x, y) >= 128) right = x
    }
    return right
  })
  assert(reach[0] >= 96 && reach[4] <= 176 && reach[4] - reach[0] >= 60)
  for (let i = 1; i < 8; i++) assert(i <= 4 ? reach[i] > reach[i-1] : reach[i] < reach[i-1])
  assert(reach[7] - reach[0] < 12)
})

test('climb alternates front grips with a hind paw braced against the left edge', () => {
  const climb = manifest.actions.find(a => a.id === manifest.events['edge.climb'])
  assert.deepEqual(manifest.actions.filter(a => 'stepFrames' in a).map(a => a.id), ['edge.climb'])
  const { stepFrames } = climb
  assert.equal(stepFrames, 4)
  assert.equal(climb.frames.length, stepFrames * 2)
  const support = []
  const grips = climb.frames.map((index, i) => {
    const im = frames[index]
    assert(contacts(im, 205, 246) >= 10)
    let total = 0, sum = 0
    const [top, bottom] = i < stepFrames ? [106, 161] : [50, 100]
    for (let y = top; y < bottom; ++y) {
      const a = alpha(im, 0, y)
      total += a
      sum += y * a
    }
    support.push(sum / total)
    return [contacts(im, 50, 100) >= 10, contacts(im, 106, 161) >= 10]
  })
  assert.deepEqual(grips, [
    [true, true], [false, true], [false, true], [false, true],
    [true, true], [true, false], [true, false], [true, false]
  ])
  for (const first of [0, stepFrames]) {
    const last = first + stepFrames - 1
    for (let i = first; i < last; ++i) assert(support[i] > support[i+1], 'grip follows the drop')
    assert(support[first] - support[last] > 18)
  }
})

test('hang has two fixed paw grips on y=0, a clear gap over the horns and local starlight', () => {
  for (const im of frames.slice(87, 95)) {
    assert(contacts(im, 55, 93, true) >= 18 && contacts(im, 163, 201, true) >= 18)
    assert.equal(contacts(im, 0, 256, true), 40)
    for (let x = 94; x < 162; ++x) assert.equal(alpha(im, x, 0), 0)
    assert(im.data.subarray(0, 256 * 4).equals(frames[87].data.subarray(0, 256 * 4)))
    assert(contacts(im, 0, 256) === 0)
  }
  assert(alpha(frames[93], 220, 26) > 200 && alpha(frames[89], 220, 26) === 0)
})

test('front paws track the 80 pt/s walk on the 96 pt stage within one logical point', () => {
  for (let i = 0; i < 10; i++) {
    const near = i < 5
    // A new contact every five ticks. Frames 8 and 13 include both paws.
    const planted = pawCenter(frames[i + 8], near ? 112 : 165, 256)
    const world = planted * 96 / 256 + (i % 5) * 80 / 24
    const target = (near ? 155 : 194) * 96 / 256 + 2.5 * 80 / 24
    assert(Math.abs(world - target) < 1, 'sliding paw on tile ' + (i + 8))
  }
})

// Sample opaque color landmarks inside small anatomical regions. This also
// catches a swapped pose, a mirrored side view, or a lost expression.
function landmark(index, left, top, right, bottom, match, images = frames) {
  const { data } = images[index]
  let count = 0, sx = 0, sy = 0
  for (let y = top; y < bottom; ++y) for (let x = left; x < right; ++x) {
    const p = (y * 256 + x) * 4
    if (data[p + 3] !== 255 || !match(data[p], data[p+1], data[p+2])) continue
    ++count
    sx += x
    sy += y
  }
  return { count, x: sx / count, y: sy / count }
}

const peach = (r, g, b) => r > 192 && r - g > 34 && b > 110 && r - b > 23 && g < b + 18
const amber = (r, g, b) => r > 136 && r < 230 && g > 59 && b < 76 && r > g + 45
const violet = (r, g, b) => b > r + 20
const lilac = (r, g, b) => r > 170 && b > 190 && b - r > 15 && r - g > 15
const tongue = (r, g, b) => r > 185 && r - g > 65 && b > 97 && b - g > 10
const gold = (r, g, b) => r > 229 && g > 140 && r - b > 70 && g - b > 40
const pupil = (r, g, b) => r < 75 && g < 52 && b < 74
const eyeWhite = (r, g, b) => r > 194 && g > 151 && b > 128 && r >= b && r - g < 58 && g >= b - 4

test('front poses keep their pads planted, loaf stays awake and hover perks both ears before tilting', () => {
  for (let i = 95; i < 119; ++i) {
    const loaf = i >= 103 && i < 111
    const rest = loaf ? 103 : 95
    for (let y = loaf ? 232 : 207; y <= 250; ++y) {
      const pads = frame => frame.data.subarray((256*y + 64)*4, (256*y + 176)*4)
      assert(pads(frames[i]).equals(pads(frames[rest])), 'shifted pads on tile ' + i)
    }
    const top = loaf ? 175 : 84
    const left = landmark(i, 66, top, 123, top + 44, amber)
    const right = landmark(i, 124, top, 178, top + 44, amber)
    if (i === 100) {
      assert.equal(left.count + right.count, 0, 'blink')
      continue
    }
    assert(left.count > 24 && right.count > 24, 'both eyes open on tile ' + i)
    assert(right.x - left.x > 42 && Math.abs((right.x + left.x) / 2 - 125) < 5)
    if (i === 95 || i === 103 || i === 118) assert(Math.abs(left.y - right.y) < 3)
    if (i === 115) assert(left.y - right.y > 10 && right.y < 95)
  }
  for (const [l, r] of [[39, 76], [178, 214]]) {
    assert.equal(landmark(111, l, 8, r, 35, violet).count, 0)
    assert(landmark(112, l, 8, r, 35, violet).count > 100)
  }
})

test('gallop compensates 2.5 body lengths/s on both supports and stretches out in flight', () => {
  for (const [start, count] of [[119, 2], [122, 3]]) {
    const contact = pawCenter(frames[start], 0, 256) * 96 / 256
    for (let i = 1; i < count; ++i) {
      const world = pawCenter(frames[start+i], 0, 256) * 96 / 256 + i * 2.5 * 96 / 24
      assert(Math.abs(world - contact) < 1, 'sliding paw on tile ' + (start+i))
    }
  }
  // Tucked vs extended. Check both ends below the belly, clear of the tail.
  for (const [l, r] of [[8, 50], [209, 247]]) {
    const reach = i => landmark(i, l, 173, r, 220, () => true).count
    assert(reach(125) > reach(121) + 300)
  }
})

test('pounce sends one toy star from the floor to the paws, back down and up again', () => {
  const gold = (r, g, b) => r > 224 && g > 142 && r - b > 77 && g - b > 46
  const arc = [[237, 219], [237, 155], [229, 116], [217, 151], [210, 171], [200, 235], [209, 216], [237, 212]]
  for (const [i, [x, y]] of arc.entries()) {
    const star = landmark(127+i, x-15, y-15, x+15, y+15, gold)
    assert(star.count > 200 && Math.hypot(star.x-x, star.y-y) < 4, 'missing star on beat ' + i)
  }
  const pads = (r, g, b) => r > 195 && r - g > 25 && r - b > 10
  assert(landmark(130, 174, 132, 202, 168, pads).count > 50)
  assert(landmark(130, 226, 132, 245, 168, pads).count > 20)
})

test('低拨先屈肘，格 6 单爪探到最远，收爪前不接触地面', () => {
  const pad = i => landmark(i, 202, 196, 255, 248, peach)
  assert.equal(pad(4).count + pad(7).count, 0)
  assert(pad(5).count > 200 && pad(6).count > 200)
  assert(pad(6).x > pad(5).x + 13 && pad(6).y > pad(5).y + 11)
  for (let i = 4; i <= 7; ++i) {
    assert(landmark(i, 0, 0, 85, 158, gold).count > 400)
    assert(landmark(i, 197, 244, 256, 255, () => true).count === 0)
  }
})

// 按源图区域的实际覆盖率重新采样，所得小图放在 256 格的左上角。
function atSize(indices, size) {
  const small = {}
  for (const i of indices) small[i] = cut(frames[i], [0, 0, 256, 256], size / 256, 0, 0)
  const sample = (i, box, match) =>
    landmark(i, ...box.map(v => Math.round(v * size / 256)), match, small)
  return { small, sample }
}

for (const size of [96, 104]) {
  test(size + ' 点下星月摇摆时爪垫与尾星反向，前两拍左右倾身，第三拍尾星触地', () => {
    const { sample } = atSize([220, 221, 222, 223, 224, 225], size)
    const pads = i => sample(i, [65, 139, 188, 210], peach)
    const tail = i => sample(i, [0, 150, 256, 256], gold)
    const horns = i => sample(i, [0, 0, 256, 73], gold)
    for (const i of [220, 221]) assert(pads(i).count > 25 && tail(i).count > 60)
    assert(pads(221).x - pads(220).x > 30 && tail(220).x - tail(221).x > 60)
    assert(horns(222).x < .46 * size && horns(223).x > .6 * size)
    for (const i of [222, 223, 224, 225]) {
      const star = tail(i)
      assert(star.count > 70 && star.x > .7 * size, '尾星 ' + i)
      assert(i === 224 ? star.y > .88 * size : star.y < .75 * size, '第三拍落点 ' + i)
    }
  })

  test(size + ' 点下正坐、趴卧、抬头、过渡和轻拨的镜像保持轮廓和颜色', () => {
    for (const i of [95, 103, 111, 4, 5, 6, 7, ...manifest.transitions.path]) {
      // 分别验证原图镜像再采样、采样后镜像。浮点覆盖率在半值处可相差一个色阶。
      const mirror = surface(256, 256)
      for (let y = 0; y < 256; y++) for (let x = 0; x < 256; x++) {
        const pixel = frames[i].data.readUInt32LE(4 * (256 * y + x))
        mirror.data.writeUInt32LE(pixel, 4 * (256 * y + 255 - x))
      }
      const left = cut(mirror, [0, 0, 256, 256], size / 256, 0, 0)
      const right = cut(frames[i], [0, 0, 256, 256], size / 256, 0, 0)
      for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
        const p = 4 * (y * 256 + x), q = 4 * (y * 256 + size - 1 - x)
        const a = left.data[p + 3], b = right.data[q + 3]
        assert.equal(a >= 128, b >= 128, '轮廓 ' + i)
        // cut 在取整后丢弃 alpha < 5 的像素。覆盖率恰为 4.5 时，
        // 浮点累加顺序可使一侧清零；此时透明一侧没有可比的 RGB。
        if ((a === 0) !== (b === 0)) {
          assert.equal(a + b, 5, '细毛 ' + i)
          continue
        }
        for (let c = 0; c < 4; c++) assert(Math.abs(left.data[p + c] - right.data[q + c]) <= 1)
      }
    }
  })

  test(size + ' 点坐趴先伸爪再收后脚，视线逐拍下降，尾星留在右侧', () => {
    const settle = [95, 207, 208, 209, 210, 103]
    const { sample } = atSize(settle, size)
    const pads = i => sample(i, [47, 218, 186, 246], peach).count
    const paws = i => sample(i, [84, 228, 164, 248], lilac).count
    let last
    for (const [beat, i] of settle.entries()) {
      const top = [90, 99, 119, 142, 163, 180][beat]
      const left = sample(i, [76, top, 124, top + 34], amber)
      const right = sample(i, [124, top, 171, top + 34], amber)
      const star = sample(i, [184, 200, 243, 256], gold)
      const body = sample(i, [0, 0, 256, 256], () => true)
      assert(left.count >= 6 && right.count >= 6 && Math.abs(left.y - right.y) < 1, '双眼平视 ' + i)
      assert(right.x - left.x > 17 && right.x - left.x < 24 && star.count > 60)
      assert(beat < 2 ? paws(i) === 0 : paws(i) > 100, '前爪触地 ' + i)
      assert(beat < 3 ? pads(i) > 60 : pads(i) === 0, '后脚收起 ' + i)
      if (last) {
        const drop = left.y - last.left.y
        assert(drop > 4 && drop < 11, '脸高变化 ' + i)
        assert(Math.hypot(star.x - last.star.x, star.y - last.star.y) < 1.6, '尾星跳变 ' + i)
        assert(Math.abs(body.x - last.body.x) < 1 && body.y > last.body.y && body.y - last.body.y < 5.5)
      }
      last = { left, star, body }
    }
  })

  test(size + ' 点转身先转头再撑起，尾星绕到左侧，同时衔接站立和首步', () => {
    const turn = [95, 211, 212, 213, 214, 0, 8]
    const all = [...turn, 207, 208, 209, 210, 103]
    const { small, sample } = atSize(all, size)
    // 取所有姿势共有的 68 × 68 实心区，缩小后只计完整落入其中的像素。
    const side = size === 96 ? 25 : 27
    for (const i of all) {
      assert.equal(landmark(i, 90, 140, 158, 208, () => true).count, 68 * 68, '源图拖动区 ' + i)
      const x = Math.ceil(90 * size / 256), y = Math.ceil(140 * size / 256)
      assert.equal(landmark(i, x, y, x + side, y + side, () => true, small).count, side * side, '拖动区 ' + i)
    }
    assert.equal(new Set(all.map(i => sha256(small[i].data))).size, all.length)
    const eyes = turn.map((i, beat) => {
      const mid = [125, 146, 158, 174, 196, 209, 209][beat]
      return [sample(i, [mid - 45, 90, mid, 142], pupil), sample(i, [mid, 90, mid + 39, 142], pupil)]
    })
    for (const [beat, pair] of eyes.entries()) {
      if (!beat) continue
      // 两种末姿都从 214 接出。远侧眼睛转窄，仍可看到瞳孔。
      const previous = eyes[Math.min(beat - 1, 4)]
      pair.forEach(({ x, y, count }, eye) => {
        const dx = x - previous[eye].x
        assert(count >= 4 && dx > 3 && dx < 10 && Math.abs(y - previous[eye].y) < 5, '视线 ' + turn[beat])
      })
    }
    assert(sample(211, [47, 218, 186, 246], peach).count > 60)
    assert(sample(212, [84, 228, 164, 248], lilac).count > 45)
    const right = i => sample(i, [184, 172, 256, 256], gold)
    const left = i => sample(i, [0, 46, 77, 205], gold)
    assert(right(211).count > 35 && right(95).y - right(211).y > 7)
    assert.equal(right(212).count + left(212).count, 0, '尾星藏在身后')
    for (const i of [213, 214, 0, 8]) {
      assert(left(i).count >= 35 && !right(i).count)
      if (i === 213) continue
      const rise = left(i === 214 ? 213 : 214).y - left(i).y
      assert(rise > 9 && rise < 19, '尾尖上扬 ' + i)
    }
  })

  test(size + ' 点下轻拨先伸肉垫，瞳孔与前爪向右', () => {
    const indices = [4, 5, 6, 7]
    const { small, sample } = atSize(indices, size)
    assert.equal(new Set(indices.map(i => sha256(small[i].data))).size, indices.length)
    const pad = i => sample(i, [202, 196, 255, 248], peach)
    assert.equal(pad(4).count + pad(7).count, 0)
    assert(pad(5).count >= 30 && pad(6).count >= 30)
    assert(pad(6).x > pad(5).x + 5 && pad(6).y > pad(5).y + 5)
    const eye = [153, 160, 195, 193]
    const dark = sample(6, eye, pupil), white = sample(6, eye, eyeWhite)
    assert(dark.count >= 12 && white.count >= 15 && dark.x > white.x + 1)
    for (const i of indices) {
      assert(sample(i, [0, 0, 102, 205], gold).count > 40, '尾星缺失 ' + i)
      assert(sample(i, [103, 55, 235, 191], amber).count >= 8, '眼睛缺失 ' + i)
    }
  })
}

test('轻拨、扑星与双向过渡在 60 Hz 下间歇跳过一次刷新仍能按序取到每一格', () => {
  // 合成时钟。三个起始相位都跳过每三次刷新中的一次，最长间隔 33.4 ms。
  const actions = manifest.actions.filter(a => ['touch.swat', 'h.pounce'].includes(a.id))
  for (const clip of [...actions, { frames: manifest.transitions.path, fps: 24 }]) {
    const { fps, frames: indices } = clip
    const expected = indices.map(i => manifest.cellMap[i])
    for (let phase = 0; phase < 3; ++phase) {
      const played = new Set()
      const reversed = new Set()
      for (let tick = 0; tick * fps < 60 * indices.length; ++tick) {
        if (tick % 3 === phase) continue
        const offset = Math.floor(tick * fps / 60)
        played.add(expected[offset])
        reversed.add(expected.at(-offset - 1))
      }
      assert.deepEqual([...played], expected)
      assert.deepEqual([...reversed], expected.toReversed())
    }
  }
})

// Sample the same anatomical landmarks on the presets used for reduced motion.
// No desktop state, pointer data or native rendering is needed to do this.
test('high five raises a front pad to eye level before the invitation, then beams on contact', () => {
  const paw = i => landmark(i, 161, 79, 220, 185, peach)
  const eyes = i => landmark(i, 65, 90, 163, 125, amber)
  assert(paw(135).count < 100)
  for (let i = 137; i < 140; ++i) assert(paw(i).y > paw(i+1).y + 5)
  assert(paw(140).count > 300 && Math.abs(paw(140).y - eyes(140).y) < 12)
  assert(eyes(140).count > 90 && eyes(141).count === 0)
  assert(paw(145).y > paw(140).y + 25 && paw(146).count < 100)
  for (let i = 135; i <= 158; ++i) {
    const seat = im => im.data.subarray(192 * 256 * 4)
    assert(seat(frames[95]).equals(seat(frames[i])), 'fixed hind paws on tile ' + i)
  }
})

test('wash licks the forepaws and presses both ears down while covering both eyes', () => {
  assert(landmark(148, 108, 119, 140, 155, tongue).count > 70)
  for (const [left, right] of [[28, 75], [179, 226]]) {
    const ear = i => landmark(i, left, 26, right, 73, violet).count
    assert(ear(149) > 550 && ear(151) === 0 && ear(152) > 200 && ear(153) === 0 && ear(155) > 550)
  }
  // Stay below the forehead freckles on the bowed head.
  for (const [left, right] of [[77, 115], [136, 174]]) {
    assert(landmark(148, left, 114, right, 142, amber).count > 24)
    assert(landmark(153, left, 114, right, 142, lilac).count > 400)
    assert.equal(landmark(153, left, 114, right, 142, amber).count, 0)
  }
})

test('stretch sends both front paws along the floor and opens a large pink yawn', () => {
  const near = i => landmark(i, 143, 218, 195, 251, peach)
  const far = i => landmark(i, 204, 218, 251, 251, peach)
  const mouth = i => landmark(i, 144, 112, 213, 197, tongue)
  assert(near(162).x + 24 < near(165).x && far(162).x + 10 < far(165).x)
  assert(near(165).count > 175 && far(165).count > 225)
  assert(mouth(163).count < 60 && mouth(165).count > 440 && !mouth(167).count)
})

test('roll turns over a pale belly and four pink soles, then regains the seat', () => {
  for (const [left, top, right, bottom] of [
    [30, 107, 89, 170], [158, 107, 210, 170], [40, 43, 114, 106], [121, 43, 194, 106]
  ]) {
    assert(landmark(177, left, top, right, bottom, peach).count > 400)
  }
  assert(landmark(177, 92, 80, 142, 147, lilac).count > 1000)
  assert(landmark(177, 75, 188, 155, 250, gold).count > 1100, 'upside-down horns')
  for (const i of [146, 158, 170, 182, 194]) assert(frames[i].data.equals(frames[95].data))
})

test('flutter reaches above, out and down on both sides and lifts the feet inside the cell', () => {
  for (const [left, right] of [[16, 54], [202, 240]]) {
    const high = i => landmark(i, left, 33, right, 95, violet).count
    const low = i => landmark(i, left, 160, right, 207, violet).count
    assert(high(186) > 400 && low(188) > 600 && high(190) > 650 && low(191) > 400)
    assert(landmark(189, left, 96, right, 139, violet).count > 500)
  }
  assert(!landmark(189, 0, 215, 256, 251, () => true).count)
})

test('sneeze tips up, snaps forward, sprays gold across the chest, then stares', () => {
  const mouth = i => landmark(i, 123, 62, 193, 201, tongue)
  const stars = i => landmark(i, 86, 185, 190, 243, gold)
  assert(mouth(200).y + 80 < mouth(201).y)
  assert(!stars(200).count && stars(201).count > 600 && stars(203).count > 340 && !stars(205).count)
  assert(stars(201).x > stars(202).x && stars(202).x > stars(203).x)
  assert(stars(201).y < stars(203).y && landmark(206, 84, 65, 195, 131, amber).count > 100)
})

test('only the two short bursts change colors and neither adds a single hit pixel', () => {
  const front = newActions()
  const unlit = performances(front[0], front[5], false)
  const changed = []
  for (const [offset, frame] of unlit.entries()) {
    const index = 135 + offset
    const a = finalize(frame, 'unlit ' + index).data
    const b = frames[index].data
    if (a.equals(b)) continue
    changed.push(index)
    for (let p = 0; p < a.length; p += 4) {
      if (a.readUInt32LE(p) === b.readUInt32LE(p)) continue
      assert(a[p+3] === 255 && b[p+3] === 255, 'changed alpha or transparent fur on tile ' + index)
    }
  }
  assert.deepEqual(changed, [141, 142, 143, 144, 201, 202, 203, 204])
})

test('distinct motion within each action, stable held head and a full wingbeat', () => {
  for (const action of manifest.actions) {
    const unique = [...new Set(action.frames)]
    const digests = unique.map(i => sha256(frames[i].data))
    assert.equal(new Set(digests).size, unique.length, action.id)
  }
  const head = frame => frame.data.subarray(0, 116 * 256 * 4)
  for (const frame of frames.slice(26, 30)) assert(head(frame).equals(head(frames[25])))
  const tips = frames.slice(34, 42).map(frame => {
    for (let y = 0; y < 256; y++) for (let x = 215; x < 256; x++) {
      if (alpha(frame, x, y) >= 128) return y
    }
    assert.fail('missing extended wing')
  })
  assert(tips[0] + 70 < tips[4] && tips[4] > tips[6] && tips[6] > tips[7])
})

test('离线重建复现完整映射和每一像素，所有分层稿都被读取并有来源说明', t => {
  const reads = t.mock.method(fs, 'readFileSync')
  const rebuilt = render()
  reads.mock.restore()
  const source = new URL('../source/', import.meta.url)
  const loaded = new Set()
  for (const { arguments: [url] } of reads.mock.calls) {
    assert(url.href.startsWith(source.href), '重建只能读取源图')
    loaded.add(url.href.slice(source.href.length))
  }
  assert.deepEqual(readdirSync(source).sort(), ['prompts.md', ...loaded].sort())
  const notes = readFileSync(new URL('prompts.md', source), 'utf8')
  for (const name of loaded) assert(notes.includes('](' + name + ')'), '缺少源图记录 ' + name)
  assert.deepEqual(rebuilt.cellMap, manifest.cellMap)
  const regenerated = formatManifest({ ...manifest, cellMap: rebuilt.cellMap, sha256: {
    'atlas.png': sha256(read('atlas.png')), 'portrait.png': sha256(read('portrait.png')),
  } })
  assert.ok(Buffer.from(regenerated).equals(read('manifest.json')), '清单需逐字节复现')
  // Compare uncompressed bytes because different zlib builds can encode differently.
  assert(rebuilt.atlas.data.equals(atlas.data), 'atlas needs repacking')
  assert(rebuilt.portrait.data.equals(portrait.data), 'portrait needs repacking')
})
