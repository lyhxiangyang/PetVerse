// Run after cargo build --offline --locked --release -p pet_core. These use the production parser.
import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { createHash } from 'node:crypto'
import { copyFileSync, existsSync, readdirSync, readFileSync, symlinkSync, writeFileSync } from 'node:fs'
import { join, resolve } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { decode, encode } from '../tools/png.mjs'
import { filenames, read, run, scratch } from './author-helpers.mjs'
import { writeGrids } from './grid.mjs'
import { directory as qingya, ends, physical, readQingya } from './qingya.mjs'

const star = fileURLToPath(new URL('../starmoon/', import.meta.url))
const manifest = dir => join(dir, 'manifest.json')
const write = (dir, value) => writeFileSync(manifest(dir), JSON.stringify(value))
const hash = data => createHash('sha256').update(data).digest('hex')

function buildReplay(dir, file) {
  const root = fileURLToPath(new URL('../../', import.meta.url))
  const release = resolve(root, process.env.CARGO_TARGET_DIR || 'target', 'release')
  const windows = process.platform === 'win32'
  const exe = join(dir, windows ? 'replay.exe' : 'replay')
  const source = fileURLToPath(new URL(file, import.meta.url))
  const env = { ...process.env }
  if (windows) {
    execFileSync('cl.exe', ['/nologo', '/std:c11', '/W4', '/WX', '/utf-8', '/TC', source,
      '/Fe' + exe, '/Fo' + join(dir, 'replay.obj'), '/link', join(release, 'pet_core.dll.lib')], { cwd: dir })
    env.PATH = release + ';' + process.env.PATH
  } else {
    const flags = process.platform === 'darwin' ? ['-mmacosx-version-min=14.0', '-liconv'] : ['-lpthread', '-ldl', '-lm']
    execFileSync('cc', ['-std=c11', '-Wall', '-Wextra', '-Werror', source,
      join(release, 'libpet_core.a'), ...flags, '-o', exe], { cwd: dir })
  }
  return { exe, env }
}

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
  assert.deepEqual([result.actions, result.usedTiles], [33, 123])
  assert.deepEqual(result.hints, [])
  const { exe, env } = buildReplay(dir, './qingya-replay.c')
  const args = [m.packId, ...event('invite.offer').acceptWindowMs,
    ...['air.fall', 'land'].map(key => physical(m, event(key).reduced)),
    ...['invite.hit', 'invite.timeout'].map(key => ends(event(key)).at(-1))]
  execFileSync(exe, args.map(String), { input: files['manifest.json'], env, cwd: dir, timeout: 15000 })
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
  assert.deepEqual(result.map(m => [m.actions, m.usedTiles]), [[1, 1], [3, 3], [4, 6], [6, 9], [32, 209]])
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
  assert.deepEqual(answer.beats.at(-1), { start: 417, end: 500, logical: 146, tile: 94, x: 1536, y: 2048 })
  run(['action', dirs[0], 'absent'], /动作 ID/)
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
    raw.replace('"schema":4', '"schema":3'),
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
