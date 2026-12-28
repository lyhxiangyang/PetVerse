import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { createHash } from 'node:crypto'
import { mkdtempSync, readFileSync, readdirSync, rmSync, symlinkSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath, pathToFileURL } from 'node:url'
import { decode, tile } from '../tools/png.mjs'
import { writeImages } from '../tools/write-images.mjs'
import { writeGrids } from './grid.mjs'

const sha256 = data => createHash('sha256').update(data).digest('hex')
const script = fileURLToPath(new URL('./grid.mjs', import.meta.url))
const fixture = stage => JSON.parse(readFileSync(new URL('./fixtures/grid-' + stage + '.json', import.meta.url)))
const filenames = ['atlas.png', 'manifest.json', 'portrait.png']

function temporaryDirectory(t) {
  const root = mkdtempSync(new URL('./网格 & 验证-', import.meta.url))
  t.after(() => rmSync(root, { recursive: true, force: true }))
  return root
}

function run(args, success) {
  const result = spawnSync(process.execPath, [script, ...args], { encoding: 'utf8', timeout: 10_000 })
  assert.ifError(result.error)
  assert.equal(result.status, success ? 0 : 1, result.stderr)
  if (!success) assert(result.stderr.length > 0)
}

test('网格命令接受空目录或新目录，结果可复建，不覆盖非空路径', t => {
  const empty = temporaryDirectory(t), parent = temporaryDirectory(t)
  const next = join(parent, 'grids')
  run([empty], true)
  run([next], true)
  assert.deepEqual(readdirSync(parent), ['grids'])
  for (const root of [empty, next]) {
    assert.deepEqual(readdirSync(root).sort(), ['a', 'b'])
    for (const stage of ['a', 'b']) assert.deepEqual(readdirSync(join(root, stage)).sort(), filenames)
  }
  run([next], false)
  for (const stage of ['a', 'b']) for (const file of filenames) {
    assert(readFileSync(join(empty, stage, file)).equals(readFileSync(join(next, stage, file))))
  }
  const target = temporaryDirectory(t)
  const keep = join(target, 'keep')
  writeFileSync(keep, 'original')
  for (const args of [[], [''], [target, 'extra'], [target], [keep]]) run(args, false)
  assert.deepEqual(readdirSync(target), ['keep'])
  assert.equal(readFileSync(keep, 'utf8'), 'original')
})

test('网格命令拒绝指向空目录的链接', { skip: process.platform === 'win32' }, t => {
  const dir = temporaryDirectory(t)
  const link = join(temporaryDirectory(t), 'link')
  symlinkSync(dir, link, 'dir')
  run([link + '/'], false)
  assert.deepEqual(readdirSync(dir), [])
})

test('两组测试网格使用相同的前六格和头像，所有像素符合颜色、位置和透明边界', t => {
  const root = temporaryDirectory(t)
  writeGrids(root)
  const colors = [0xffae43ff, 0xef7090ff, 0x78bf47ff, 0xab82ebff, 0xff7751ff, 0xffca31ff,
    0x638feeff, 0xeb62c9ff, 0x34ca8dff]
  const [a, b] = ['a', 'b'].map(stage => {
    const read = name => readFileSync(join(root, stage, name))
    const atlas = read('atlas.png'), portrait = read('portrait.png')
    const sha256s = { 'atlas.png': sha256(atlas), 'portrait.png': sha256(portrait) }
    assert.deepEqual(JSON.parse(read('manifest.json')), { ...fixture(stage), sha256: sha256s })
    const sheet = decode(atlas), icon = decode(portrait)
    assert.deepEqual([sheet.width, sheet.height, icon.width, icon.height], [384, stage === 'a' ? 256 : 384, 128, 128])
    assert(icon.data.equals(tile(sheet, 0, 128).data))
    return { sheet, portrait }
  })
  assert(a.portrait.equals(b.portrait))
  assert(b.sheet.data.subarray(0, a.sheet.data.length).equals(a.sheet.data))
  for (const [i, color] of colors.entries()) {
    const { data } = tile(b.sheet, i, 128)
    for (let y = 0; y < 128; y++) for (let x = 0; x < 128; x++) {
      const solid = x >= 24 && x < 104 && y >= 16 && y < 112
      assert.equal(data.readUInt32BE(4 * (128 * y + x)), solid ? color : 0, '格 ' + i)
    }
    for (const [u, v] of [[.43, .42], [.57, .42], [.32, .72], [.68, .72]]) {
      const x = Math.floor(u * 128), y = Math.floor(v * 128)
      for (let dy = -5; dy <= 5; ++dy) for (let dx = -5; dx <= 5; ++dx) {
        assert.equal(data[4 * (128 * (y + dy) + x + dx) + 3], 255, '取样区 ' + i)
      }
    }
  }
})

test('A、B 同一标识，所有格均可达，菜单、触摸、拖动、自主与回复均在清单内绑定', () => {
  const sit = { id: 'sit', frames: [0, 2], fps: 4, loop: true, zones: 'front' }
  const blink = { id: 'blink', frames: [4, 1, 5, 0], ms: [60, 120, 140, 80], reduced: 5 }
  const tap = { id: 'tap', frames: [3, 2, 3, 0], fps: 8, reduced: 3 }
  const flash = { id: 'flash', frames: [6, 1, 8, 6], ms: [70, 130, 90, 110], reduced: 8 }
  const hold = { id: 'hold', frames: [7], fps: 4, loop: true }
  for (const stage of ['a', 'b']) {
    const expanded = stage === 'b'
    const pack = fixture(stage)
    const { schema, id, version, displayName, defaultName, welcome, cell, columns, rows, baseline, actions, events, zones } = pack
    assert.deepEqual([schema, id, version, displayName, defaultName, welcome, cell, columns, rows, baseline],
      [3, 'test.grid', expanded ? '1.1.0' : '1.0.0', '校验', '校验', '测试', 128, 3, expanded ? 3 : 2, 112])
    assert.deepEqual([pack.facing, pack.hit], ['right', 'alpha'])
    assert(!('cellMap' in pack))
    assert(!('welcomeBubble' in pack))
    assert(!('proactive' in pack))
    assert.deepEqual(actions, expanded ? [sit, blink, tap, flash, hold] : [sit, blink, tap])
    assert.deepEqual(new Set(Object.values(events)), new Set(actions.map(a => a.id)))
    assert.deepEqual(new Set(actions.flatMap(a => a.frames)), new Set(Array.from({ length: 3 * rows }, (_, i) => i)))
    assert.deepEqual([events['pose.sit'], events['touch.pat'], events['hover.greet'], events['air.glide']],
      ['sit', 'tap', 'tap', 'blink'])
    assert.equal(events['drag.hold'], expanded ? 'hold' : undefined)
    assert.equal(events['custom.flash'], expanded ? 'flash' : undefined)
    const manual = [{ label: '闪烁', clip: 'blink' }]
    const autonomy = [{ clip: 'tap', base: 12, energyDelta: -3 }]
    const front = [{ event: 'touch.face', rect: [.22, .28, .62, .54] }]
    if (expanded) {
      manual.push({ label: '变色', event: 'custom.flash' })
      autonomy.push({ event: 'custom.flash', base: 10 })
      front.push({ event: 'custom.flash', rect: [.24, .64, .4, .8] })
    }
    assert.deepEqual(pack.manual, manual)
    assert.deepEqual(pack.autonomy, autonomy)
    assert.deepEqual(zones, { front })
    assert.deepEqual(pack.replies, { greet: expanded
      ? [{ text: '{name}扩展', event: 'custom.flash' }] : [{ text: '{name}基础', clip: 'blink' }] })
    for (const left of [false, true]) {
      const at = (x, y) => {
        const u = left ? 1 - x : x
        return zones.front.find(({ rect: [l, t, r, d] }) => l <= u && u < r && t <= y && y < d)?.event ?? 'touch.pat'
      }
      assert.equal(at(.43, .42), 'touch.face')
      assert.equal(events[at(.43, .42)], expanded ? 'flash' : 'blink')
      assert.equal(at(left ? .68 : .32, .72), expanded ? 'custom.flash' : 'touch.pat')
      assert.equal(at(left ? .32 : .68, .72), 'touch.pat')
    }
  }
})

test('网格的帧表与双端逐拍取样时刻一致，含减弱动效和表演收尾', () => {
  const times = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400]
  const expected = {
    blink: [4, 4, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 0, 0, 0],
    flash: [6, 6, 6, 6, 1, 1, 1, 1, 8, 8, 6, 6, 6, 6, 0],
    tap: [3, 3, 3, 3, 3, 2, 2, 2, 2, 3, 3, 3, 3, 0, 0]
  }
  for (const stage of ['a', 'b']) {
    const { actions, events, manual } = fixture(stage)
    const action = id => actions.find(a => a.id === id)
    const sit = action(events['pose.sit']).frames[0]
    for (const item of manual) {
      const { id, frames, ms, reduced } = action(item.clip ?? events[item.event])
      const ends = ms.map((_, i) => ms.slice(0, i + 1).reduce((sum, n) => sum + n))
      assert.equal(ends.at(-1), 400)
      assert.deepEqual(times.map(t => frames[ends.findIndex(end => t < end)] ?? sit), expected[id])
      assert.deepEqual(times.map(t => t < ends.at(-1) ? reduced : sit),
        [...Array(14).fill(id === 'blink' ? 5 : 8), 0])
    }
    const tap = action(events['touch.pat'])
    assert.deepEqual(times.map(t => tap.frames[Math.floor(t * tap.fps / 1000)]), expected.tap)
  }
})

test('重建仅更新摘要和可选映射，保留作者的版本、重排顺序与主动交流条目', t => {
  const root = temporaryDirectory(t)
  writeGrids(root)
  const dir = pathToFileURL(join(root, 'a') + '/')
  const path = new URL('manifest.json', dir)
  const authored = fixture('a')
  authored.version = '2.3.4'
  authored.actions.push({ id: 'fade', frames: [5, 0], ms: [150, 90] })
  authored.events['custom.fade'] = 'fade'
  authored.manual.push({ label: '渐变', event: 'custom.fade' })
  authored.autonomy[0].category = 'idle'
  authored.reunion = { calm: 'fade', play: 'tap' }
  authored.welcomeBubble = 'note'
  authored.replies.greet[0].bubble = 'night'
  authored.replies.greet.unshift({ ...authored.replies.greet[0], bubble: 'mist' })
  // 同一句可用于不同话题和样式。只给一款示例，编号稀疏且用到最后一槽。
  const proactive = { version: 1, lines: [
    { id: 'B64', topic: 'daily', bubble: 'note', when: 'settled', minDay: 1, text: '试试看？',
      example: true, invite: { accept: '试试', later: '稍后', reply: '变了。', clip: 'fade' } },
    { id: 'B37', topic: 'surprise', bubble: 'cloud', when: 'morning', minDay: 91, text: '试试看？',
      invite: { accept: '看看', later: '下次吧', reply: '闪一下。', clip: 'tap' } }
  ] }
  const read = name => readFileSync(new URL(name, dir))
  const images = { atlas: decode(read('atlas.png')), portrait: decode(read('portrait.png')) }
  function rebuild(cellMap) {
    writeFileSync(path, JSON.stringify({ ...authored, sha256: {} }))
    writeImages(dir, { ...images, cellMap })
    const first = readFileSync(path)
    const expected = { ...authored, sha256: {
      'atlas.png': sha256(read('atlas.png')), 'portrait.png': sha256(read('portrait.png'))
    } }
    if (cellMap) expected.cellMap = cellMap
    assert.deepEqual(JSON.parse(first), expected)
    writeImages(dir, { ...images, cellMap })
    assert(readFileSync(path).equals(first))
  }
  rebuild()
  authored.proactive = proactive
  rebuild()
  authored.actions.reverse()
  authored.proactive.lines.reverse()
  rebuild([0, 1, 2, 3, 4, 5])
  delete authored.proactive
  rebuild([0, 1, 2, 3, 4, 5])
})
