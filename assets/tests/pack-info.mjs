import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { createHash } from 'node:crypto'
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, symlinkSync, truncateSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { crc32 } from 'node:zlib'
import { encode, surface } from '../tools/png.mjs'
import { writeGrids } from './grid.mjs'

const script = fileURLToPath(new URL('../tools/pack-info.mjs', import.meta.url))
const sha256 = bytes => createHash('sha256').update(bytes).digest('hex')
const sample = surface(64, 32)
sample.data.fill(255)
const png = encode(sample)

function run(args, error) {
  // Nx can force color on a host that disables it. Keep Node warnings visible.
  const env = { ...process.env }
  delete env.NO_COLOR
  delete env.FORCE_COLOR
  const result = spawnSync(process.execPath, [script, ...args], { env, encoding: 'utf8', timeout: 10_000 })
  assert.ifError(result.error)
  if (error) {
    assert.equal(result.status, 1)
    assert.equal(result.stdout, '')
    assert.match(result.stderr, error)
    assert(!result.stderr.includes('网格 & test'))
  } else {
    assert.equal(result.status, 0, result.stderr)
    assert.equal(result.stderr, '')
    return JSON.parse(result.stdout)
  }
}

function temporaryDirectory(t) {
  const dir = mkdtempSync(new URL('./网格 & test-', import.meta.url))
  t.after(() => rmSync(dir, { recursive: true, force: true }))
  return dir
}

function fixture(t) {
  const dir = temporaryDirectory(t)
  const atlas = join(dir, 'atlas.png'), portrait = join(dir, 'portrait.png')
  writeFileSync(atlas, png)
  writeFileSync(portrait, png)
  return { dir, atlas, portrait }
}

test('pack-info 只读两张图片，无清单、非 sRGB 标记或非 JSON 的草稿都可用', t => {
  const { dir, atlas } = fixture(t)
  // Omit the optional sRGB chunk. Hash the actual bytes without re-encoding.
  const withoutTag = Buffer.concat([png.subarray(0, 33), png.subarray(46)])
  writeFileSync(atlas, withoutTag)
  const expected = { cell: 16, columns: 4, rows: 2, sha256: {
    'atlas.png': sha256(withoutTag), 'portrait.png': sha256(png)
  } }
  assert.deepEqual(run([dir, '16']), expected)
  assert.deepEqual(readdirSync(dir).sort(), ['atlas.png', 'portrait.png'])
  const draft = join(dir, 'manifest.json')
  writeFileSync(draft, '未完成的动作和事件')
  assert.deepEqual(run([dir, '16']), expected)
  assert.equal(readFileSync(draft, 'utf8'), '未完成的动作和事件')
  assert(readFileSync(atlas).equals(withoutTag))
})

test('pack-info 能直接生成星月、晴芽与两组临时网格的布局和摘要', t => {
  const root = temporaryDirectory(t)
  writeGrids(root)
  const starmoon = fileURLToPath(new URL('../starmoon/', import.meta.url))
  const qingya = fileURLToPath(new URL('../qingya/', import.meta.url))
  for (const dir of [starmoon, qingya, join(root, 'a'), join(root, 'b')]) {
    const { cell, columns, rows, sha256 } = JSON.parse(readFileSync(join(dir, 'manifest.json')))
    assert.deepEqual(run([dir, String(cell)]), { cell, columns, rows, sha256 })
  }
})

test('pack-info 拒绝错误参数和非普通文件，超限先于读取与解码', t => {
  const { dir, atlas, portrait } = fixture(t)
  run([], /Usage/)
  for (const size of ['15', '513', '16.5', '0x20']) run([dir, size], /integer cell/)
  run([dir, '17'], /atlas.png.*multiples/)
  run([atlas, '16'], /directory/)
  truncateSync(atlas, 32 * 1024 * 1024 + 1)
  run([dir, '16'], /atlas.png.*32 MiB/)
  writeFileSync(atlas, png)
  truncateSync(portrait)
  run([dir, '16'], /portrait.png.*32 MiB/)
  rmSync(portrait)
  run([dir, '16'], /portrait.png.*ENOENT/)
  mkdirSync(portrait)
  run([dir, '16'], /portrait.png.*regular file/)
})

test('pack-info 不跟随所选目录或图片文件的符号链接', { skip: process.platform === 'win32' }, t => {
  const { dir, atlas, portrait } = fixture(t)
  // Leave system ancestors alone. Only the selected directory and files matter.
  const link = join(dir, 'copy')
  symlinkSync(dir, link, 'dir')
  run([link + '/', '16'], /directory/)
  rmSync(atlas)
  symlinkSync(portrait, atlas, 'file')
  run([dir, '16'], /atlas.png.*regular file/)
})

function header(width, height, format = 6, interlace = 0) {
  const data = Buffer.from(png)
  data.writeUInt32BE(width, 16)
  data.writeUInt32BE(height, 20)
  data[25] = format
  data[28] = interlace
  data.writeUInt32BE(crc32(data.subarray(12, 29)), 29)
  return data
}

test('pack-info 拒绝错误尺寸、过多图格、破损、动画、非 RGBA8、交错和全透明图', t => {
  const { dir, atlas, portrait } = fixture(t)
  const damaged = Buffer.from(png)
  damaged[damaged.length - 22] ^= 1
  const animated = Buffer.from(png)
  animated.write('acTL', 37)
  animated.writeUInt32BE(crc32(animated.subarray(37, 42)), 42)
  for (const [bytes, error] of [
    [header(8193, 1), /dimensions/], [header(8192, 4096), /dimensions/],
    [header(2048, 2048), /4096 cells/], [header(64, 32, 2), /RGBA8/],
    [header(64, 32, 6, 1), /RGBA8/], [damaged, /CRC/], [animated, /acTL/],
    [png.subarray(0, -1), /Truncated/], [encode(surface(32, 32)), /visible/]
  ]) {
    writeFileSync(atlas, bytes)
    run([dir, '16'], error)
  }
  writeFileSync(atlas, png)
  writeFileSync(portrait, header(4097, 1))
  run([dir, '16'], /portrait.png.*4096/)
  writeFileSync(portrait, encode(surface(16, 16)))
  run([dir, '16'], /portrait.png.*visible/)
})
