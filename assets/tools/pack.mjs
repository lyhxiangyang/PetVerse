import { createHash } from 'node:crypto'
import assert from 'node:assert/strict'
import { mkdirSync, writeFileSync } from 'node:fs'
import { pathToFileURL } from 'node:url'
import { copy, encode, surface, tile } from './png.mjs'
import { sheet } from './layers.mjs'
import { animate } from './motion.mjs'
import { extraActions } from './play.mjs'
import { newActions } from './curiosity.mjs'
import { swat, chase } from './chase.mjs'
import { performances } from './performances.mjs'

// Generated plush interiors often peak at 252–253. PNG stores straight RGB:
// restore only near-opaque coverage, never multiply or lighten the edge colors.
export function finalize(image, name, minimum = .25) {
  let solid = 0
  for (let i = 3; i < image.data.length; i += 4) {
    if (image.data[i] < 250) continue
    image.data[i] = 255
    solid++
  }
  assert(solid >= image.width * image.height * minimum, name + ' lacks an opaque interior')
  return image
}

export function render() {
  const source = sheet('poses.png', 1536, 1024, true)
  const portrait = finalize(copy(surface(512, 512), source, 0, 0, 1024, 512, 512, 512), 'portrait')
  const frames = animate(source, swat())
  assert.equal(frames.length, 47)
  frames.push(...extraActions(source))
  assert.equal(frames.length, 95)
  frames.push(...newActions())
  assert.equal(frames.length, 135)
  frames.push(...chase(frames[95]))
  assert.equal(frames.length, 151)
  frames.push(...performances(frames[95], frames[100]))
  assert.equal(frames.length, 223)
  // 每张透明稿两行，每行一段过渡。过渡只占逻辑格，不分配动作编号。
  for (const file of ['transitions.png', 'hunt.png']) {
    const poses = sheet(file, 1024, 512, true)
    for (let i = 0; i < 8; i++) frames.push(tile(poses, i))
  }
  assert.equal(frames.length, 239)
  // 动作和时钟始终使用逻辑格。按首次出现顺序装入，复用前核对完整 RGBA。
  const atlas = surface(2048, 7424)
  const packed = new Map()
  const cellMap = frames.map((frame, i) => {
    // Only the head and a paw may be visible while peeking from behind the edge.
    const partial = i >= 71 && i < 79
    finalize(frame, 'tile ' + i, partial ? .13 : .25)
    const key = hash(frame.data)
    const previous = packed.get(key)
    if (previous) {
      assert(frame.data.equals(previous.data))
      return previous.index
    }
    const index = packed.size
    copy(atlas, frame, (index % 8) * 256, Math.floor(index / 8) * 256)
    packed.set(key, { index, data: frame.data })
    return index
  })
  assert.equal(packed.size, 232)
  return { atlas, portrait, cellMap }
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex')
const actions = [
  ['idle.stand', 0, 4, 4, true], ['touch.swat', 4, 4, 10, false],
  ['walk.edge', 8, 10, 24, true], ['touch.pat', 18, 7, 24, false],
  ['drag.hold', 25, 5, 24, true], ['fall', 30, 4, 24, true],
  ['h.glide', 34, 8, 24, true], ['land', 42, 5, 24, false],
  ['idle.look', 47, 8, 8, false], ['h.starplay', 55, 8, 8, false],
  ['idle.rest', 63, 8, 4, false], ['edge.peek', 71, 8, 4, true],
  ['edge.climb', 79, 8, 12, true], ['edge.hang', 87, 8, 6, true],
  ['idle.front', 95, 8, 4, true], ['idle.loaf', 103, 8, 4, true],
  ['touch.hover', 111, 8, 8, false], ['run.edge', 119, 8, 24, true],
  ['h.pounce', 127, 8, 8, false], ['touch.chase', 135, 16, 24, false],
  ['touch.highfive', 151, 12, 12, false], ['idle.wash', 163, 12, 8, false],
  ['idle.yawn', 175, 12, 8, false], ['play.roll', 187, 12, 8, false],
  ['h.flutter', 199, 12, 12, false], ['h.sneeze', 211, 12, 12, false]
].map(([id, start, count, fps, loop], i) => ({ id, code: i + 1, start, count, fps, loop }))

const transitions = [
  { id: 'settle', start: 223, count: 4, fps: 24 },
  { id: 'turn', start: 227, count: 4, fps: 24 },
  { id: 'stalk', start: 231, count: 4, fps: 24 },
  { id: 'miss', start: 235, count: 4, fps: 24 }
]

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  const runtime = new URL('../starmoon/', import.meta.url)
  const images = render()
  const png = encode(images.atlas, { filtered: true })
  const portrait = encode(images.portrait)
  const manifest = {
    schema: 2, id: 'H.starmoon', version: '0.5.0', cell: 256, columns: 8, rows: 29,
    cellMap: images.cellMap, actions, transitions,
    facing: 'right', baseline: 250, hit: 'alpha',
    durationMs: { 'touch.pat': 700, land: 350 },
    sha256: { 'atlas.png': hash(png), 'portrait.png': hash(portrait) }
  }
  mkdirSync(runtime, { recursive: true })
  writeFileSync(new URL('atlas.png', runtime), png)
  writeFileSync(new URL('portrait.png', runtime), portrait)
  writeFileSync(new URL('manifest.json', runtime), JSON.stringify(manifest, null, 2) + '\n')
}
