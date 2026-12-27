import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readdirSync, readFileSync } from 'node:fs'
import { test } from 'node:test'
import { decode, surface, tile } from '../tools/png.mjs'
import { finalize, render } from '../tools/pack.mjs'

const dir = new URL('../starmoon/', import.meta.url)
const read = name => readFileSync(new URL(name, dir))
const sha256 = data => createHash('sha256').update(data).digest('hex')
const manifest = JSON.parse(read('manifest.json'))
const atlas = decode(read('atlas.png'))
const portrait = decode(read('portrait.png'))
const frames = Array.from({ length: 47 }, (_, i) => tile(atlas, i))

test('H.starmoon 0.1.0 — native action codes, absolute tiles and playback clocks', () => {
  const { schema, id, version, cell, columns, rows, baseline, facing, hit } = manifest
  assert.deepEqual([schema, id, version, cell, columns, rows, baseline, facing, hit],
    [1, 'H.starmoon', '0.1.0', 256, 8, 6, 250, 'right', 'alpha'])
  assert.deepEqual(manifest.actions.map(a => [a.code, a.id, a.start, a.count, a.fps, a.loop]), [
    [1, 'idle.stand', 0, 4, 4, true], [2, 'idle.sit', 4, 4, 4, true],
    [3, 'walk.edge', 8, 10, 24, true], [4, 'touch.pat', 18, 7, 24, false],
    [5, 'drag.hold', 25, 5, 24, true], [6, 'fall', 30, 4, 24, true],
    [7, 'h.glide', 34, 8, 24, true], [8, 'land', 42, 5, 24, false]
  ])
  assert.deepEqual(manifest.durationMs, { 'touch.pat': 700, land: 350 })
})

test('only the three runtime files, checked sRGB RGBA8, one 12 MiB atlas and blank tile 47', () => {
  assert.deepEqual(readdirSync(dir).sort(), ['atlas.png', 'manifest.json', 'portrait.png'])
  assert.deepEqual([atlas.width, atlas.height, atlas.data.length], [2048, 1536, 12 * 1024 * 1024])
  assert.deepEqual([portrait.width, portrait.height], [512, 512])
  assert.deepEqual(manifest.sha256, { 'atlas.png': sha256(read('atlas.png')), 'portrait.png': sha256(read('portrait.png')) })
  assert(tile(atlas, 47).data.every(b => b === 0))
  const damaged = read('atlas.png')
  damaged[Math.floor(damaged.length / 2)] ^= 1
  assert.throws(() => decode(damaged), /CRC/)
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

test('all 47 sprites and the portrait retain clear padding, soft edges and opaque area at 96 and 104 px', () => {
  for (const [i, im] of [...frames, portrait].entries()) {
    const tag = i === 47 ? 'portrait' : 'tile ' + i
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
      margin = Math.min(margin, x, y, width - 1 - x, height - 1 - y)
    }
    assert(margin >= 3, tag + ' spills into the gutter')
    assert(solid >= .25 * width * height, tag + ' insufficient solid core')
    assert(soft > width, tag + ' lost fur alpha')
    for (const size of [96, 104]) {
      assert(solidAtSize(im, size) > .25 * size * size, tag + ' too transparent at ' + size)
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
    const ground = i < 25 || i >= 42
    let last = 255
    while (last && !Array.from({ length: 256 }, (_, x) => alpha(frame, x, last)).some(a => a >= 128)) last--
    if (ground) assert.equal(last, 250, 'tile ' + i)
    else assert(last <= 245, 'tile ' + i + ' grazes the ground')
    if (i < 4 || (i >= 18 && i < 25) || i >= 42) {
      assert(Math.abs(pawCenter(frame, 130, 181) - 157) < 1.5, 'sliding paw on tile ' + i)
    }
    assert.equal(alpha(frame, 128, 150), 255, 'missing torso on tile ' + i)
  }
  assert(frames[46].data.equals(frames[0].data))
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

test('distinct motion within each action, stable held head and a full wingbeat', () => {
  for (const action of manifest.actions) {
    const digests = frames.slice(action.start, action.start + action.count).map(im => sha256(im.data))
    assert.equal(new Set(digests).size, action.count, action.id)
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

test('the normalized source and rig reproduce every runtime pixel offline', () => {
  const rebuilt = render()
  // Compare uncompressed bytes because different zlib builds can encode differently.
  assert(rebuilt.atlas.data.equals(atlas.data), 'atlas needs repacking')
  assert(rebuilt.portrait.data.equals(portrait.data), 'portrait needs repacking')
})
