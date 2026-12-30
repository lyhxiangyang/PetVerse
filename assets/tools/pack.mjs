import { createHash } from 'node:crypto'
import assert from 'node:assert/strict'
import { writeImages } from './write-images.mjs'
import { pathToFileURL } from 'node:url'
import { copy, surface, tile } from './png.mjs'
import { finalize, readSheet } from './cels.mjs'
import { sheet } from './layers.mjs'
import { animate } from './motion.mjs'
import { extraActions } from './play.mjs'
import { newActions } from './curiosity.mjs'
import { swat } from './swat.mjs'
import { performances } from './performances.mjs'
import { ledgeFrames } from './ledge.mjs'

export { finalize }

// Split above the bottom row horns. Align the two planted forepaws on
// the train, the brow during suspension and the seated pads for each tap.
const interactions = [
  {
    name: 'ride', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 418, 808, 1254], grounded: [0, 1, 2, 3, 4],
    scale: i => i < 5 ? [[13, 20], [8, 13], [8, 11], [12, 19], [7, 10]][i] : [13, 20],
    anchors: [
      [279, 357, 177, 251], [287, 352, 177, 251], [202, 362, 128, 251],
      [245, 349, 157, 251], [208, 350, 128, 251], [231, 80, 145, 57],
      null, [212, 100, 145, 57], null
    ]
  },
  {
    name: 'echo', width: 1254, height: 1254, columns: 2, rows: 2,
    grounded: true, scale: () => [3, 7],
    anchors: [
      [304, 582, 126, 251], [286, 580, 126, 251],
      [305, 586, 126, 251], [300, 579, 126, 251]
    ]
  },
  {
    // Track the near eye as the wings sweep down and the tail catches up.
    // Only the last drawing bears weight. Row three starts above y=836.
    name: 'star-rise-alpha', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 418, 800, 1254], grounded: [5],
    scale: i => [[59, 100], [59, 100], [16, 25], [16, 25], [33, 50], [11, 16]][i],
    anchors: [
      [292, 102, 174, 64], [289, 100, 171, 63], [282, 104, 167, 74],
      [311, 167, 181, 117], [264, 175, 161, 128], [255, 350, 160, 251],
      null, null, null
    ]
  }
]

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
  // Append after the original transition path. A null anchor means the
  // source pose is unused, even if it would fit in the physical grid.
  for (const spec of interactions) {
    const art = readSheet(new URL('../source/', import.meta.url), spec)
    for (const [i, anchor] of spec.anchors.entries()) {
      if (anchor !== null) frames.push(art.frame(i))
    }
  }
  assert.equal(frames.length, 232)
  frames.push(...ledgeFrames())
  assert.equal(frames.length, 259)
  // The left column shows the feather in contact and both eyes covered.
  // Keep the pads planted in the same place as the seated lead-ins.
  const feather = readSheet(new URL('../source/', import.meta.url), {
    name: 'star-feather', width: 1254, height: 1254, columns: 2, rows: 2,
    grounded: true, scale: () => [3, 7],
    anchors: [[307, 597, 125, 251], null, [307, 596, 125, 251], null]
  })
  frames.push(feather.frame(0), feather.frame(2))
  // Register the seated pads just left of centre, leaving the raised
  // tail and the whole soap bubble visible beside the face.
  const bubble = readSheet(new URL('../source/', import.meta.url), {
    name: 'star-bubble', width: 1254, height: 1254, columns: 1, rows: 1,
    grounded: true, scale: () => [1, 5], anchors: [[634, 1188, 118, 251]]
  })
  frames.push(bubble.frame(0))
  assert.equal(frames.length, 262)
  // 动作和时钟始终使用逻辑格。按首次出现顺序装入，复用前核对完整 RGBA。
  const columns = 16, rows = 16
  const atlas = surface(256 * columns, 256 * rows)
  const packed = new Map()
  const cellMap = frames.map((frame, i) => {
    // The first new cell must follow the 226 old physical drawings.
    if (i === 232) assert.equal(packed.size, 226)
    if (i === 259) assert.equal(packed.size, 253)
    if (i === 261) assert.equal(packed.size, 255)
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
  assert.equal(cellMap[261], 255)
  assert.equal(packed.size, columns * rows)
  return { atlas, portrait, cellMap }
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex')

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  writeImages(new URL('../starmoon/', import.meta.url), render())
}
