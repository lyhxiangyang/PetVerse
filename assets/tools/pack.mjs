import { createHash } from 'node:crypto'
import assert from 'node:assert/strict'
import { writeImages } from './write-images.mjs'
import { pathToFileURL } from 'node:url'
import { copy, surface, tile } from './png.mjs'
import { sheet } from './layers.mjs'
import { animate } from './motion.mjs'
import { extraActions } from './play.mjs'
import { newActions } from './curiosity.mjs'
import { swat } from './swat.mjs'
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
  frames.push(...performances(frames[95], frames[100]))
  assert.equal(frames.length, 207)
  // 正坐到趴卧、正坐到侧身。过渡只占逻辑格，不分配动作编号。
  const poses = sheet('transitions.png', 1024, 512, true)
  for (let i = 0; i < 8; i++) frames.push(tile(poses, i))
  assert.equal(frames.length, 215)
  // 动作和时钟始终使用逻辑格。按首次出现顺序装入，复用前核对完整 RGBA。
  const columns = 11, rows = 19
  const atlas = surface(256 * columns, 256 * rows)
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
    copy(atlas, frame, (index % columns) * 256, Math.floor(index / columns) * 256)
    packed.set(key, { index, data: frame.data })
    return index
  })
  assert.equal(packed.size, columns * rows)
  return { atlas, portrait, cellMap }
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex')

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  writeImages(new URL('../starmoon/', import.meta.url), render())
}
