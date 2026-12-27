import { createHash } from 'node:crypto'
import assert from 'node:assert/strict'
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { pathToFileURL } from 'node:url'
import { copy, decode, encode, surface } from './png.mjs'
import { animate } from './motion.mjs'

// Generated plush interiors often peak at 252–253. PNG stores straight RGB:
// restore only near-opaque coverage, never multiply or lighten the edge colors.
export function finalize(image, name) {
  let solid = 0
  for (let i = 3; i < image.data.length; i += 4) {
    if (image.data[i] < 250) continue
    image.data[i] = 255
    solid++
  }
  assert(solid >= image.width * image.height * .25, name + ' lacks an opaque interior')
  return image
}

export function render() {
  const source = decode(readFileSync(new URL('../source/poses.png', import.meta.url)))
  assert.deepEqual([source.width, source.height], [1536, 1024])
  const portrait = finalize(copy(surface(512, 512), source, 0, 0, 1024, 512, 512, 512), 'portrait')
  const frames = animate(source, portrait)
  assert.equal(frames.length, 47)
  const atlas = surface(2048, 1536)
  frames.forEach((frame, i) => {
    copy(atlas, finalize(frame, 'tile ' + i), (i % 8) * 256, Math.floor(i / 8) * 256)
  })
  return { atlas, portrait }
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex')
const actions = [
  ['idle.stand', 0, 4], ['idle.sit', 4, 4], ['walk.edge', 8, 10], ['touch.pat', 18, 7],
  ['drag.hold', 25, 5], ['fall', 30, 4], ['h.glide', 34, 8], ['land', 42, 5],
].map(([id, start, count], i) => ({
  id, code: i + 1, start, count, fps: i < 2 ? 4 : 24, loop: i !== 3 && i !== 7
}))

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  const runtime = new URL('../starmoon/', import.meta.url)
  const images = render()
  const png = encode(images.atlas)
  const portrait = encode(images.portrait)
  const manifest = {
    schema: 1, id: 'H.starmoon', version: '0.1.0', cell: 256, columns: 8, rows: 6, actions,
    facing: 'right', baseline: 250, hit: 'alpha',
    durationMs: { 'touch.pat': 700, land: 350 },
    sha256: { 'atlas.png': hash(png), 'portrait.png': hash(portrait) }
  }
  mkdirSync(runtime, { recursive: true })
  writeFileSync(new URL('atlas.png', runtime), png)
  writeFileSync(new URL('portrait.png', runtime), portrait)
  writeFileSync(new URL('manifest.json', runtime), JSON.stringify(manifest, null, 2) + '\n')
}
