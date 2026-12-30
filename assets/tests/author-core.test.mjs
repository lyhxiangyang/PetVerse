// Run after cargo build --offline --locked --release -p pet_core. These use the production parser.
import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { createHash } from 'node:crypto'
import { copyFileSync, existsSync, readdirSync, readFileSync, symlinkSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { qingyaVariant } from '../../tools/test-qingya.mjs'
import { decode, encode } from '../tools/png.mjs'
import { buildReplay, filenames, read, run, scratch } from './author-helpers.mjs'
import './author-schema.mjs'
import './author-ledge.mjs'
import './author-chain.mjs'
import './author-bubble.mjs'
import './scenes.mjs'
import './ledge.mjs'
import './chains.mjs'
import './bubbles.mjs'
import './social.mjs'
import { writeGrids } from './grid.mjs'
import { directory as qingya, ends, physical, readQingya } from './qingya.mjs'

const star = fileURLToPath(new URL('../starmoon/', import.meta.url))
const manifest = dir => join(dir, 'manifest.json')
const write = (dir, value) => writeFileSync(manifest(dir), JSON.stringify(value))
const hash = data => createHash('sha256').update(data).digest('hex')

test('内存预览实测单格停表、分区、心形、闪星与星月六种反应，逐拍核验图格和截止', t => {
  const dir = scratch(t)
  const single = join(dir, 'single'), zones = join(dir, 'zones')
  run(['new', single])
  run(['new', zones, '--zones'])
  run(['check', star, single, zones])
  const { exe, env } = buildReplay(dir, './art-replay.c')
  for (const [sample, path] of Object.entries({ star, single, zones })) {
    execFileSync(exe, [sample], { input: readFileSync(manifest(path)), env, cwd: dir, timeout: 15000 })
  }
})

test('晴芽与星月身份独立，真库内存预览核验击掌、失撑、双向滑翔与减弱落地', t => {
  const dir = scratch(t)
  const { m, event, files } = readQingya()
  const [original, result] = run(['check', star, qingya])
  assert.notEqual(original.packId, result.packId)
  assert.deepEqual([result.version, result.actions, result.usedTiles], ['1.6.0', 97, 220])
  assert.deepEqual(result.hints, [])
  const { exe, env } = buildReplay(dir, './qingya-replay.c')
  const args = [m.packId, ...event('invite.offer').acceptWindowMs,
    ...['air.fall', 'land'].map(key => physical(m, event(key).reduced)),
    ...['invite.hit', 'invite.timeout'].map(key => ends(event(key)).at(-1))]
  execFileSync(exe, args.map(String), { input: files['manifest.json'], env, cwd: dir, timeout: 15000 })
})

test('作者工具逐拍核对自主数组主次片段，真库拒绝遮住首格的接缝和空白实格', t => {
  const dir = scratch(t)
  const { m, variants } = readQingya()
  for (const key of ['idle.play', 'idle.wave']) for (const clip of variants(key)) {
    const stops = ends(clip)
    const beats = clip.frames.map((logical, i) => ({
      start: i ? stops[i - 1] : 0, end: stops[i], logical, tile: logical,
      x: logical % 14 * 256, y: Math.floor(logical / 14) * 256
    }))
    assert.deepEqual(run(['action', qingya, clip.id]), {
      id: clip.id, cell: 256, loop: false, reducedTile: clip.reduced, beats
    })
  }
  for (const file of ['atlas.png', 'portrait.png']) copyFileSync(join(qingya, file), join(dir, file))
  for (const [index, fps] of [[26, 24], [26, 40], [31, 16]]) {
    const bad = structuredClone(m)
    bad.actions[index].autoJoin.fps = fps
    write(dir, bad)
    run(['check', dir], /manifest\.json \(-6\).*join obscures first frame/)
  }
  for (const index of [26, 31]) {
    const bad = structuredClone(m)
    bad.actions[index].frames[1] = 220
    write(dir, bad)
    run(['check', dir], /物理格 220 没有可见像素/)
  }
  // Official ordering is a fixture constraint. A different author's legal
  // order, aliases and missing optional cross.point remain valid.
  const other = qingyaVariant(m)
  write(dir, other)
  const [checked] = run(['check', dir])
  assert.deepEqual([checked.packId, checked.actions, checked.usedTiles], [other.packId, 97, 220])
})

test('真库在 96、104 点逐毫秒切帧，两包直绑、落地过渡与三拍静姿匹配清单裁片', t => {
  const dir = scratch(t)
  const { exe, env } = buildReplay(dir, './play-replay.c')
  for (const pack of [star, qingya]) {
    const input = readFileSync(manifest(pack))
    const m = JSON.parse(input)
    const place = pack === star ? [214, 213, 212, 211] : [0, 3, 4, 5]
    const caught = pack === star ? place : [73, 74, 75, 76]
    const scenes = [
      [1116, 'land.place_ledge', place], [1502, 'ride.right'], [1503, 'ride.up'],
      [1504, 'ride.down'], [1501, 'ride.left'], [1505, 'ride.stop'], [1506, 'drag.swing'],
      [1101, 'drag.catch'], [1104, 'drag.wait'], [1117, 'land.catch_ledge', caught],
      [1511, 'echo.first'], [1512, 'echo.second'], [1513, 'echo.third']
    ]
    const expected = scenes.flatMap(([code, key, join = []]) => {
      const clip = m.actions.findIndex(a => a.id === m.events[key])
      const action = m.actions[clip]
      const starts = [0, ...ends(action).slice(0, -1)]
      // This route starts facing left. Only the rightward ride turns it.
      const row = (ms, tile) => [code, ms, clip, tile, physical(m, tile), Number(code !== 1502)]
      return [...action.frames.map((tile, i) => row(starts[i], tile)),
        ...join.map((tile, i) => row(183 + Math.ceil(i * 1000 / 24), tile))]
    })
    for (const size of [96, 104]) {
      const output = execFileSync(exe, [String(size), pack === star ? '160' : '180'],
        { input, env, cwd: dir, timeout: 15000, encoding: 'utf8' })
      const trace = output.trim().split(/\r?\n/).map(line => line.split(' ').map(Number))
      assert.deepEqual(trace, expected, m.defaultName + ' ' + size)
    }
  }
})

test('按真实 Pack API 统计可见物理格，验证最小包、分区、原生回放夹具及正式清单', t => {
  const root = scratch(t)
  writeGrids(root)
  const dirs = ['simple', 'zones', 'a', 'b'].map(name => join(root, name))
  run(['new', dirs[0]])
  run(['new', dirs[1], '--zones'])
  const result = run(['check', ...dirs, star])
  assert.equal(new Set(result.map(m => m.packId)).size, 5)
  assert.deepEqual(result.flatMap(m => m.hints), [])
  assert.deepEqual(result.map(m => [m.actions, m.usedTiles]), [[1, 1], [3, 3], [4, 6], [6, 9], [86, 256]])
  assert.equal(result.at(-1).version, '0.14.0')
  for (const source of dirs.slice(2)) {
    const original = read(source), dest = source + '-copy'
    assert.equal(original.schema, 6)
    const { packId } = run(['clone', source, dest])
    assert.notEqual(packId, original.packId)
    assert.deepEqual(read(dest), { ...original, packId })
    for (const name of ['atlas.png', 'portrait.png']) {
      assert(readFileSync(join(source, name)).equals(readFileSync(join(dest, name))))
    }
  }
  const moving = run(['action', dirs[1], 'blink'])
  assert.deepEqual(moving, {
    id: 'blink', cell: 128, loop: false, reducedTile: 2,
    beats: [
      { start: 0, end: 80, logical: 2, tile: 2, x: 256, y: 0 },
      { start: 80, end: 200, logical: 1, tile: 1, x: 128, y: 0 },
      { start: 200, end: 320, logical: 2, tile: 2, x: 256, y: 0 },
      { start: 320, end: 400, logical: 0, tile: 0, x: 0, y: 0 }
    ]
  })
  const answer = run(['action', star, 'touch.answer'])
  assert.deepEqual(answer.beats.map(beat => beat.end), [84, 167, 250, 334, 417, 500])
  assert.deepEqual(answer.beats.at(-1), { start: 417, end: 500, logical: 146, tile: 94, x: 3584, y: 1280 })
  run(['action', dirs[0], 'absent'], /动作 ID/)
})

test('作者工具按映射裁出星月摇摆与晴芽三拍回弹，保留每拍边界', () => {
  assert.deepEqual(run(['action', star, 'drag.swing']), {
    id: 'drag.swing', cell: 256, loop: false, reducedTile: 25,
    beats: [
      { start: 0, end: 145, logical: 220, tile: 214, x: 1536, y: 3328 },
      { start: 145, end: 220, logical: 25, tile: 25, x: 2304, y: 256 },
      { start: 220, end: 375, logical: 221, tile: 215, x: 1792, y: 3328 },
      { start: 375, end: 460, logical: 25, tile: 25, x: 2304, y: 256 }
    ]
  })
  assert.deepEqual(run(['action', qingya, 'echo.third']), {
    id: 'echo.third', cell: 256, loop: false, reducedTile: 1,
    beats: [
      { start: 0, end: 85, logical: 133, tile: 133, x: 1792, y: 2304 },
      { start: 85, end: 160, logical: 134, tile: 134, x: 2048, y: 2304 }
    ]
  })
})

test('两包旧实画格按原行宽裁片，星月用 cellMap，晴芽保持逻辑号', () => {
  assert.deepEqual(run(['action', star, 'chain.repeat']).beats[1],
    { start: 120, end: 640, logical: 260, tile: 254, x: 3584, y: 3840 })
  assert.deepEqual(run(['action', qingya, 'answer.tap']).beats[2],
    { start: 220, end: 480, logical: 213, tile: 213, x: 768, y: 3840 })
  assert.deepEqual(run(['action', star, 'cross.land']).beats[1],
    { start: 90, end: 350, logical: 258, tile: 252, x: 3072, y: 3840 })
  assert.deepEqual(run(['action', qingya, 'cross.land']).beats[1],
    { start: 90, end: 350, logical: 201, tile: 201, x: 1280, y: 3584 })
  assert.deepEqual(run(['action', star, 'land.glide']).beats[0],
    { start: 0, end: 70, logical: 231, tile: 225, x: 256, y: 3584 })
  assert.deepEqual(run(['action', qingya, 'answer.gaze']).beats[1],
    { start: 260, end: 1010, logical: 174, tile: 174, x: 1536, y: 3072 })
})

test('按顺序检查分区覆盖，空区仍遮挡后区，提示不阻止合法包另存', t => {
  const root = scratch(t)
  const src = join(root, 'areas'), dst = join(root, 'copy')
  run(['new', src, '--zones'])
  const m = read(src)
  m.actions.push({ id: 'spare', frames: [0], fps: 1 })
  m.zones.front.unshift(
    { part: 'empty', rect: [0, 0, .5, .4] },
    { part: 'empty', rect: [.5, 0, 1, .4] }
  )
  write(src, m)
  const [{ hints }] = run(['check', src])
  assert.deepEqual(hints, [
    'actions[3] 没有生效的绑定', 'zones[0][0] 命中后无动作', 'zones[0][1] 命中后无动作',
    'zones[0][2] 在 96×96 采样中太小或被前区挡住'
  ])
  assert.notEqual(run(['clone', src, dst]).packId, m.packId)
})

test('另存只换根 packId，保留同值动作 ID、中文名称、键转义、排版、版本和原图', t => {
  const root = scratch(t)
  const src = join(root, '原包'), dst = join(root, '另存')
  run(['new', src, '--zones'])
  const m = read(src)
  m.packId = 'a1111111-2222-4333-8444-555555555555'
  m.events['pose.base'] = m.actions[0].id = m.packId
  m.version = '10.4.5'
  m.defaultName = 'packId'
  m.displayName = '色块 "[]'
  const prefix = '"p\\u0061ckId" : '
  const raw = JSON.stringify(m, null, 3).replace('"packId": "' + m.packId + '"',
    prefix + '"\\u0061' + m.packId.slice(1) + '"')
  writeFileSync(manifest(src), raw)
  writeFileSync(join(src, 'author-notes'), '仅留在原包')
  const { packId } = run(['clone', src, dst])
  assert.notEqual(packId, m.packId)
  assert.deepEqual(read(dst), { ...m, packId })
  assert.equal(readFileSync(manifest(dst), 'utf8'), raw.replace('"\\u0061' + m.packId.slice(1) + '"', JSON.stringify(packId)))
  assert.equal(readFileSync(manifest(src), 'utf8'), raw)
  assert.deepEqual(readdirSync(dst).sort(), filenames)
  for (const file of ['atlas.png', 'portrait.png']) {
    assert(readFileSync(join(src, file)).equals(readFileSync(join(dst, file))))
  }
  assert.deepEqual(run(['check', src, dst]).map(r => r.packId), [m.packId, packId])
  run(['clone', src, dst], /已存在/)
  run(['clone', src, join(src, 'nested')], /源包内/)
  assert.deepEqual(read(dst), { ...m, packId })
  assert(!existsSync(join(src, 'nested')))
})

test('同号无论包内容、版本和显示名是否一致都报冲突，核对不改源文件', t => {
  const root = scratch(t)
  const src = join(root, 'a'), dst = join(root, 'b')
  run(['new', src])
  run(['new', dst])
  copyFileSync(manifest(src), manifest(dst))
  run(['check', src, dst], /第 1 和第 2 .*packId 重复/)
  const next = { ...read(dst), version: '1.1.0', displayName: '不同名称' }
  write(dst, next)
  run(['check', star, src, dst], /第 2 和第 3 .*packId 重复/)
  assert.deepEqual(read(dst), next)
})

test('另存前严格解析原始字节，禁止把坏清单洗成新包', t => {
  const root = scratch(t)
  const src = join(root, 'bad'), dst = join(root, 'unused')
  run(['new', src, '--zones'])
  const m = read(src), raw = JSON.stringify(m)
  for (const bad of [
    '\ufeff' + raw, raw + '{}', Buffer.concat([Buffer.from(raw), Buffer.from([0xff])]),
    raw.replace('{', '{"p\\u0061ckId":"' + m.packId + '",'),
    raw.replace('"fps":1', '"fps":1.0'),
    raw.replace('"frames":[0]', '"frames":[0],"fr\\u0061mes":[0]'),
    raw.replace(m.packId, 'ABCDEFAB-2222-4333-8444-555555555555'),
    raw.replace(m.packId, 'a1111111-2222-5333-8444-555555555555'),
    raw.replace(m.packId, 'a1111111-2222-4333-6444-555555555555'),
    raw.replace('"pose.base":"still"', '"pose.base":"missing"'),
    JSON.stringify({ ...m, defaults: { 'touch.part.top': 'missing' } }),
    JSON.stringify({ ...m, events: { ...m.events, 'answer.look': { reaction: 'love' } } }),
    ...['welcome', 'help', 'replies', 'proactive', 'instance_id', 'seed', 'autonomy']
      .map(field => JSON.stringify({ ...m, [field]: '禁止注入' }))
  ]) {
    writeFileSync(manifest(src), bad)
    run(['clone', src, dst], /manifest.json \(-[23456]\)/)
    assert(!existsSync(dst))
  }
  writeFileSync(manifest(src), raw + ' '.repeat(1024 * 1024))
  run(['clone', src, dst], /1 MiB/)
  assert(!existsSync(dst))
})

test('作者工具严格拒绝不支持的清单、部分节拍和无效的乘窗、摇摆与回拍绑定', t => {
  const root = scratch(t)
  const src = join(root, 'block'), dst = join(root, 'unused')
  run(['new', src, '--zones'])
  const m = read(src)
  function reject(value, error) {
    write(src, value)
    run(['clone', src, dst], error)
    assert(!existsSync(dst))
  }
  for (const schema of [3, 4, 5, 8]) reject({ ...m, schema }, /manifest\.json \(-3\)/)

  // Different event and clip names, with a mix of direct, named and default
  // bindings. The physical cells alone must not grant a missing beat.
  m.actions.push(
    { id: 'balance', frames: [1], ms: [600], mirror: 'never' },
    { id: 'sway', frames: [1, 2], ms: [150, 150] },
    { id: 'beat', frames: [2, 0], ms: [90, 90] }
  )
  m.facing = 'left'
  m.reactions.drum = { clip: 'beat' }
  m.events['ride.left'] = 'balance'
  m.events['drag.swing'] = 'sway'
  m.events['echo.first'] = { reaction: 'drum' }
  m.defaults['ride.stop'] = 'balance'
  m.defaults['echo.second'] = 'beat'
  m.defaults['echo.third'] = 'beat'
  write(src, m)
  assert.deepEqual(run(['check', src])[0].hints, [])
  const invalid = /manifest\.json \(-6\)/
  const keys = ['echo.first', 'echo.second', 'echo.third']
  for (const key of keys) {
    const bad = structuredClone(m)
    delete bad.events[key]
    delete bad.defaults[key]
    reject(bad, invalid)
    const single = structuredClone(m)
    for (const other of keys.filter(k => k !== key)) {
      delete single.events[other]
      delete single.defaults[other]
    }
    reject(single, invalid)
  }
  for (const [id, options] of [
    ['balance', { ms: [601] }], ['balance', { loop: true }],
    ['sway', { ms: [149, 150] }], ['sway', { ms: [600, 601] }],
    ['beat', { ms: [90, 91] }], ['beat', { loop: true }]
  ]) {
    const bad = structuredClone(m)
    Object.assign(bad.actions.find(a => a.id === id), options)
    reject(bad, invalid)
  }
  reject({ ...m, defaults: { ...m.defaults, 'echo.first': 'balance' } }, invalid)
  reject({ ...m, events: { ...m.events, 'land.place_ledge': 'balance' } }, invalid)
  reject({ ...m, reactions: { ...m.reactions, drum: { clip: 'beat', fx: 'spark' } } }, invalid)
  const hidden = structuredClone(m)
  hidden.actions.find(a => a.id === 'beat').zones = 'front'
  delete hidden.actions[0].zones
  reject(hidden, /manifest\.json \(-5\).*unreachable touch part/)
  m.actions.find(a => a.id === 'sway').ms = [600, 600]
  write(src, m)
  assert.equal(run(['action', src, 'sway']).beats.at(-1).end, 1200)
})

test('图片必须同批、尺寸一致；按 cellMap 核验减弱格和过渡格，允许未用透明格', t => {
  const root = scratch(t)
  const src = join(root, 'bad'), dst = join(root, 'unused')
  run(['new', src, '--zones'])
  const file = join(src, 'atlas.png')
  const m = read(src)
  const damaged = readFileSync(file)
  damaged[damaged.length - 22] ^= 1
  const original = decode(readFileSync(file))
  writeFileSync(file, damaged)
  run(['clone', src, dst], /atlas.png.*CRC/)
  // Keep visible spare cells but make cell 2 exactly one alpha unit below threshold.
  for (let y = 0; y < 128; ++y) {
    for (let x = 256; x < 384; ++x) original.data[4 * (y * 384 + x) + 3] = 7
  }
  const png = encode(original)
  writeFileSync(file, png)
  run(['clone', src, dst], /atlas.png.*摘要/)
  m.sha256['atlas.png'] = hash(png)
  write(src, { ...m, rows: 2 })
  run(['clone', src, dst], /行列数/)
  write(src, m)
  run(['clone', src, dst], /物理格 2/)
  m.cellMap = [0, 1, 1, 2]
  write(src, m)
  assert.equal(run(['check', src])[0].usedTiles, 2)
  m.actions[0].reduced = 3
  write(src, m)
  run(['clone', src, dst], /物理格 2/)
  delete m.actions[0].reduced
  m.transitions = { poses: { front: 0 }, path: [3] }
  write(src, m)
  run(['clone', src, dst], /物理格 2/)
  assert(!existsSync(dst))
  original.data[4 * 256 + 3] = 8
  const visible = encode(original)
  writeFileSync(file, visible)
  m.sha256['atlas.png'] = hash(visible)
  write(src, m)
  assert.equal(run(['check', src])[0].usedTiles, 3)
  const link = join(root, 'link')
  symlinkSync(src, link, 'junction')
  run(['clone', link, dst], /链接/)
  assert(!existsSync(dst))
})
