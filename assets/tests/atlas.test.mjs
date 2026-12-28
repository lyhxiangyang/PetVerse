import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import fs, { readdirSync, readFileSync } from 'node:fs'
import { test } from 'node:test'
import { decode, surface, tile } from '../tools/png.mjs'
import { finalize, render } from '../tools/pack.mjs'
import { newActions } from '../tools/curiosity.mjs'
import { cut } from '../tools/layers.mjs'
import { performances } from '../tools/performances.mjs'

const dir = new URL('../starmoon/', import.meta.url)
const read = name => readFileSync(new URL(name, dir))
const sha256 = data => createHash('sha256').update(data).digest('hex')
const manifest = JSON.parse(read('manifest.json'))
const atlas = decode(read('atlas.png'))
const portrait = decode(read('portrait.png'))
const frames = manifest.cellMap.map(index => tile(atlas, index))

test('H.starmoon 0.5.0 动作编号、逻辑格和播放时钟', () => {
  const { schema, id, version, cell, columns, rows, baseline, facing, hit } = manifest
  assert.deepEqual([schema, id, version, cell, columns, rows, baseline, facing, hit],
    [2, 'H.starmoon', '0.5.0', 256, 8, 29, 250, 'right', 'alpha'])
  assert.deepEqual(manifest.actions.map(a => [a.code, a.id, a.start, a.count, a.fps, a.loop]), [
    [1, 'idle.stand', 0, 4, 4, true], [2, 'touch.swat', 4, 4, 10, false],
    [3, 'walk.edge', 8, 10, 24, true], [4, 'touch.pat', 18, 7, 24, false],
    [5, 'drag.hold', 25, 5, 24, true], [6, 'fall', 30, 4, 24, true],
    [7, 'h.glide', 34, 8, 24, true], [8, 'land', 42, 5, 24, false],
    [9, 'idle.look', 47, 8, 8, false], [10, 'h.starplay', 55, 8, 8, false],
    [11, 'idle.rest', 63, 8, 4, false], [12, 'edge.peek', 71, 8, 4, true],
    [13, 'edge.climb', 79, 8, 12, true], [14, 'edge.hang', 87, 8, 6, true],
    [15, 'idle.front', 95, 8, 4, true], [16, 'idle.loaf', 103, 8, 4, true],
    [17, 'touch.hover', 111, 8, 8, false], [18, 'run.edge', 119, 8, 24, true],
    [19, 'h.pounce', 127, 8, 8, false], [20, 'touch.chase', 135, 16, 24, false],
    [21, 'touch.highfive', 151, 12, 12, false], [22, 'idle.wash', 163, 12, 8, false],
    [23, 'idle.yawn', 175, 12, 8, false], [24, 'play.roll', 187, 12, 8, false],
    [25, 'h.flutter', 199, 12, 12, false], [26, 'h.sneeze', 211, 12, 12, false]
  ])
  assert.deepEqual(manifest.durationMs, { 'touch.pat': 700, land: 350 })
  assert.deepEqual(manifest.transitions, [
    { id: 'settle', start: 223, count: 4, fps: 24 },
    { id: 'turn', start: 227, count: 4, fps: 24 },
    { id: 'stalk', start: 231, count: 4, fps: 24 },
    { id: 'miss', start: 235, count: 4, fps: 24 }
  ])
})

test('运行时只有三件套，图集为带校验的 58 MiB sRGB RGBA8', () => {
  assert.deepEqual(readdirSync(dir).sort(), ['atlas.png', 'manifest.json', 'portrait.png'])
  assert.deepEqual([atlas.width, atlas.height, atlas.data.length], [2048, 7424, 58 * 1024 * 1024])
  assert.deepEqual([portrait.width, portrait.height], [512, 512])
  assert.deepEqual(manifest.sha256, { 'atlas.png': sha256(read('atlas.png')), 'portrait.png': sha256(read('portrait.png')) })
  assert.equal(read('manifest.json').includes(13), false, 'manifest must stay LF on every platform')
  const damaged = read('atlas.png')
  damaged[Math.floor(damaged.length / 2)] ^= 1
  assert.throws(() => decode(damaged), /CRC/)
})

test('239 个逻辑格按顺序复用 7 个末帧，物理格 0–231 无空格、无重复', () => {
  const clips = [...manifest.actions, ...manifest.transitions]
  const used = clips.flatMap(({ start, count }) => Array.from({ length: count }, (_, i) => start + i))
  assert.deepEqual(used, frames.map((_, i) => i), '每个逻辑格恰好属于一个动作或过渡')
  let next = 0
  const expected = Array.from({ length: 239 }, (_, i) => {
    if (i === 46) return 0
    if ([150, 162, 174, 186, 198, 210].includes(i)) return 94
    return next++
  })
  assert.deepEqual(manifest.cellMap, expected)
  assert.equal(next, 232)
  const digests = new Set()
  for (let i = 0; i < next; ++i) {
    const { data } = tile(atlas, i)
    assert(data.some((a, p) => p % 4 === 3 && a === 255))
    digests.add(sha256(data))
  }
  assert.equal(digests.size, next)
})

test('保留 abd08f5 的前 28 行与头像 RGBA，单独锁定 8 张逗玩过渡', () => {
  const end = 2048 * 7168 * 4
  assert.equal(sha256(atlas.data.subarray(0, end)), 'fc4a68ff342cbf52dd9ae25bbf200ed675c8f2b19f41ee2a77792c33b70c2c37')
  assert.equal(sha256(atlas.data.subarray(end)), 'a61a0d792ac69ef571eb460ef3d4324653376562dc3982b70ded4a07f73d08be')
  assert.equal(sha256(portrait.data), 'a5a406c03aa52fb926f463405cdfee0a83844db5bcac519380a8d7f18acf67a3')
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
    const airborne = [121, 125, 126, 130, 131].includes(i) || (i >= 138 && i <= 147) ||
      (i >= 202 && i <= 208) || (i >= 235 && i <= 238)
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
    [111, 96, 91], [119, 128, 113], [127, 84, 149], [135, 101, 114, 16],
    [151, 95, 143, 12], [163, 95, 142, 12], [175, 92, 150, 12], [187, 92, 162, 12],
    [199, 98, 98, 12], [211, 101, 133, 12]]) {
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
  const support = []
  const grips = frames.slice(79, 87).map((im, i) => {
    assert(contacts(im, 205, 246) >= 10)
    let total = 0, sum = 0
    for (let y = i < 4 ? 106 : 50; y < (i < 4 ? 161 : 100); ++y) {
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
  for (const beat of [0, 4]) {
    for (let i = beat; i < beat + 3; ++i) assert(support[i] > support[i+1], 'grip follows the drop')
    assert(support[beat] - support[beat+3] > 18)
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

test('高扑从正坐转头，压低蓄力，向前腾跃，双爪捞合，落稳为正坐', () => {
  // 局部坐标只跟踪姿势。水平前移和在新落点坐稳由核心计算。
  const forehead = i => landmark(i, 98, 10, 235, 175, gold)
  assert(forehead(137).y > forehead(135).y + 65)
  assert(forehead(140).y < forehead(137).y - 70)
  const far = i => landmark(i, 204, 45, 253, 113, peach)
  const near = i => landmark(i, 115, 105, 166, 149, peach)
  for (let i = 142; i <= 144; ++i) {
    assert(near(i).count > 300 && far(i).count > 225)
    if (i > 142) assert(far(i).y < far(i - 1).y && near(i).y < near(i - 1).y)
  }
  const cupped = i => landmark(i, 187, 66, 253, 127, peach).count
  assert(cupped(145) > 420 && cupped(146) < 125)
  for (let i = 136; i <= 148; ++i) {
    assert(landmark(i, 0, 0, 102, 205, gold).count > 400)
    assert.equal(landmark(i, 185, 200, 256, 256, gold).count, 0)
    if (i >= 138 && i <= 147) assert(landmark(i, 0, 231, 256, 246, () => true).count > 75)
  }
  for (const i of [135, 149]) {
    const feet = im => im.data.subarray(194 * 256 * 4)
    assert(feet(frames[i]).equals(feet(frames[95])))
  }
  assert(frames[150].data.equals(frames[95].data))
})

// 按源图区域的实际覆盖率重新采样，所得小图放在 256 格的左上角。
function atSize(indices, size) {
  const small = {}
  for (const i of indices) small[i] = cut(frames[i], [0, 0, 256, 256], size / 256, 0, 0)
  const sample = (i, box, match) =>
    landmark(i, ...box.map(v => Math.round(v * size / 256)), match, small)
  return { small, sample }
}

const stalk = [231, 232, 233, 234]
const miss = [235, 236, 237, 238]

// 近眼、远眼、额月中心和尾星中心。框以 256 格计，颜色和锐度均在缩小后取样。
const features = [
  [[143, 95, 181, 125], [197, 87, 220, 115], [180, 78], [38, 96]],
  [[150, 128, 187, 158], [203, 117, 224, 146], [187, 110], [91, 66]],
  [[159, 167, 194, 194], [207, 157, 226, 183], [190, 151], [61, 44]],
  [[164, 180, 200, 209], [212, 170, 232, 197], [197, 164], [136, 79]],
  [[154, 76, 186, 105], [192, 61, 211, 86], [178, 60], [28, 75]],
  [[160, 115, 193, 146], [203, 107, 221, 134], [193, 100], [36, 63]],
  [[145, 117, 179, 147], [191, 114, 210, 144], [186, 101], [39, 54]],
  [[128, 103, 163, 134], [175, 93, 196, 124], [163, 85], [41, 73]]
]

function eyeEdges({ data }, box, size) {
  const [l, t, r, b] = box.map(v => Math.round(v * size / 256))
  const luma = p => (54 * data[p] + 183 * data[p + 1] + 19 * data[p + 2]) / 256
  let count = 0
  for (let y = t; y < b; ++y) for (let x = l; x < r; ++x) {
    const p = 4 * (y * 256 + x)
    for (const q of [p + 4, p + 1024]) {
      if (data[p + 3] === 255 && data[q + 3] === 255 && Math.abs(luma(p) - luma(q)) >= 80) count++
    }
  }
  return count
}

function silhouetteDifference(a, b) {
  let changed = 0, union = 0
  for (let i = 0; i < a.length; i++) {
    changed += a[i] ^ b[i]
    union += a[i] | b[i]
  }
  return changed / union
}

for (const size of [96, 104]) {
  test(size + ' 点蹲伏与踏空逐格可辨，镜像时连细毛命中也跟随画面', () => {
    const masks = frames.map(frame => {
      const small = cut(frame, [0, 0, 256, 256], size / 256, 0, 0)
      return Uint8Array.from({ length: size * size }, (_, p) =>
        Number(alpha(small, p % size, Math.floor(p / size)) >= 128))
    })
    for (const i of [...stalk, ...miss]) {
      for (const [j, other] of masks.entries()) {
        if (i === j) continue
        assert(silhouetteDifference(masks[i], other) > .13, '轮廓过近 ' + i + '/' + j)
      }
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
        assert.equal(left.data[p + 3] > 0, right.data[q + 3] > 0, '命中 ' + i)
        assert.equal(left.data[p + 3] >= 128, right.data[q + 3] >= 128, '轮廓 ' + i)
        for (let c = 0; c < 4; c++) assert(Math.abs(left.data[p + c] - right.data[q + c]) <= 1)
      }
    }
  })

  test(size + ' 点蹲伏与踏空衔接原动作，眼、爪、尾星与翅膀各有独立行程', () => {
    const ground = [95, ...stalk, 137, 138, 139, 140, 119]
    const air = [143, 144, 145, ...miss, 30, 31, 32, 33, 34]
    const { small, sample } = atSize([...ground, ...air], size)
    for (const [group, l, t, side] of [[ground, 104, 142, 61], [air, 113, 85, 66]]) {
      const x = Math.ceil(l * size / 256), y = Math.ceil(t * size / 256)
      const n = Math.floor((side - 1) * size / 256)
      for (const i of group) {
        assert.equal(landmark(i, l, t, l + side, t + side, () => true).count, side * side, '实心区 ' + i)
        assert.equal(landmark(i, x, y, x + n, y + n, () => true, small).count, n * n, '拖动区 ' + i)
      }
    }
    const iris = (r, g, b) => r > g + 12 && g > b - 9 && b < 74 && r < 215 && g < 120
    const around = ([x, y], d) => [x - d, y - d, x + d, y + d]
    const eyes = [], tails = []
    for (const i of [...stalk, ...miss]) {
      const [near, far, [mx, my], tip] = features[i - 231]
      const [l, t, r, b] = near
      const inset = [l + 4, t + 5, r - 2, b - 1] // 略去上眼线
      const eye = sample(i, inset, iris), sclera = sample(i, inset, eyeWhite)
      const tail = sample(i, around(tip, 23), gold)
      assert(sample(i, near, pupil).count >= 15 && sample(i, far, pupil).count >= 4, '双眼 ' + i)
      assert(eyeEdges(small[i], near, size) >= 20, '近眼模糊 ' + i)
      assert(eye.count >= 15 && sclera.count >= 20 && eye.x > sclera.x + 2, '朝右看 ' + i)
      assert(i < 236 ? eye.y < sclera.y - 1 : eye.y > sclera.y + .5, '追视方向 ' + i)
      assert(sample(i, around([mx, my], 10), gold).count >= 12 && tail.count >= 65, '月纹与尾星 ' + i)
      assert(sample(i, [mx, my - 7, mx + 8, my], violet).count >= 2, '月纹缺口 ' + i)
      eyes[i] = eye
      tails[i] = tail
    }
    for (const i of [232, 233, 234]) {
      assert(eyes[i].x > eyes[i - 1].x + 1 && eyes[i].y > eyes[i - 1].y + 4, '逐拍下压 ' + i)
      assert(sample(i, [196, 216, 251, 250], lilac).count >= 50, '前爪贴地 ' + i)
    }
    assert(sample(231, [196, 216, 251, 250], lilac).count < 10)
    assert(tails[231].y > tails[232].y + 9 && tails[232].y > tails[233].y + 7)
    assert(tails[232].x > tails[233].x + 9 && tails[234].x > tails[233].x + 25)
    const rear = i => sample(i, [16, 213, 58, 245], lilac)
    assert(rear(234).y < rear(233).y - 1, '压低头部时后腿蹬起')

    const pads = [
      [[135, 107, 174, 137], [217, 71, 250, 103]],
      [[169, 181, 208, 212], [217, 149, 251, 183]],
      [[124, 194, 162, 221], [188, 186, 225, 218]],
      [[117, 183, 156, 220], [165, 176, 204, 215]]
    ].map((pair, k) => pair.map(box => sample(235 + k, box, peach)))
    for (const j of [0, 1]) {
      assert(pads[0][j].count >= 30 && pads[1][j].count >= 23 && pads[2][j].count >= 25)
      assert(pads[1][j].y > pads[0][j].y + 25 && pads[2][j].x < pads[1][j].x - 8, '双爪向下捞合')
      assert(pads[3][j].count >= 50, '收起后腿，露出脚垫')
    }
    const wing = i => sample(i, [210, 135, 249, 192], lilac)
    assert(wing(235).count + wing(236).count < 5 && wing(237).count > 70)
    assert(wing(238).y > wing(237).y + 1.5 && wing(238).count > wing(237).count, '翼尖下展')
  })

  test(size + ' 点坐趴先伸爪再收后脚，视线逐拍下降，尾星留在右侧', () => {
    const settle = [95, 223, 224, 225, 226, 103]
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
    const turn = [95, 227, 228, 229, 230, 0, 8]
    const all = [...turn, 223, 224, 225, 226, 103]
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
      // 两种末姿都从 230 接出。远侧眼睛转窄，仍可看到瞳孔。
      const previous = eyes[Math.min(beat - 1, 4)]
      pair.forEach(({ x, y, count }, eye) => {
        const dx = x - previous[eye].x
        assert(count >= 4 && dx > 3 && dx < 10 && Math.abs(y - previous[eye].y) < 5, '视线 ' + turn[beat])
      })
    }
    assert(sample(227, [47, 218, 186, 246], peach).count > 60)
    assert(sample(228, [84, 228, 164, 248], lilac).count > 45)
    const right = i => sample(i, [184, 172, 256, 256], gold)
    const left = i => sample(i, [0, 46, 77, 205], gold)
    assert(right(227).count > 35 && right(95).y - right(227).y > 7)
    assert.equal(right(228).count + left(228).count, 0, '尾星藏在身后')
    for (const i of [229, 230, 0, 8]) {
      assert(left(i).count >= 35 && !right(i).count)
      if (i === 229) continue
      const rise = left(i === 230 ? 229 : 230).y - left(i).y
      assert(rise > 9 && rise < 19, '尾尖上扬 ' + i)
    }
  })

  test(size + ' 点下低拨肉垫探出，高扑双爪伸向右上，起落衔接正坐', () => {
    const indices = [4, 5, 6, 7, ...Array.from({ length: 16 }, (_, i) => 135 + i)]
    const { small, sample } = atSize([...indices, 95], size)
    assert.equal(new Set(indices.map(i => sha256(small[i].data))).size, indices.length)
    const pad = i => sample(i, [202, 196, 255, 248], peach)
    assert.equal(pad(4).count + pad(7).count, 0)
    assert(pad(5).count >= 30 && pad(6).count >= 30)
    assert(pad(6).x > pad(5).x + 5 && pad(6).y > pad(5).y + 5)
    // 沿近侧眼睛检查视线。轻拨时瞳孔偏右，转头和腾跃时又明显上抬。
    for (const [i, eye] of [[6, [153, 160, 195, 193]], [135, [107, 86, 144, 112]], [142, [148, 87, 180, 112]]]) {
      const dark = sample(i, eye, pupil), white = sample(i, eye, eyeWhite)
      assert(dark.count >= 12 && white.count >= 15 && dark.x > white.x + 1)
      if (i !== 6) assert(dark.y < white.y - 2)
    }
    const crown = i => sample(i, [98, 10, 235, 175], gold)
    assert(crown(137).y > crown(135).y + 25 && crown(140).y < crown(137).y - 27)
    const far = i => sample(i, [204, 45, 253, 113], peach)
    const near = i => sample(i, [115, 105, 166, 149], peach)
    // 画面上方的假想目标。捞到最高点后才向内合拢。
    const distance = p => Math.hypot(.82 * size - p.x, -3 - p.y)
    for (let i = 142; i <= 144; ++i) {
      assert(near(i).count >= 40 && far(i).count >= 30 && far(i).x > near(i).x + 24)
    }
    assert(distance(far(144)) < distance(far(142)) - 3)
    assert(distance(near(144)) < distance(near(142)) - 1)
    assert(far(145).count > 40 && far(146).count < 20)
    const center = i => sample(i, [0, 0, 256, 256], () => true).x
    let last = center(95)
    for (let i = 135; i <= 150; ++i) {
      // 在格内检查横向跳变。核心从每次起跳的位置施加向前位移。
      const cx = center(i)
      assert(Math.abs(cx - last) < (i === 135 || i === 150 ? 1.5 : 6), '重心突变 ' + i)
      last = cx
    }
    for (const i of indices) {
      const seated = i === 135 || i >= 149
      const tail = seated ? [185, 211, 222, 251] : [0, 0, 102, 205]
      assert(sample(i, tail, gold).count > 40, '尾星缺失 ' + i)
      if (i < 147 || seated) assert(sample(i, [103, 55, 235, 191], amber).count >= 8, '眼睛缺失 ' + i)
    }
  })
}

test('轻拨、高扑与双向过渡在 60 Hz 下间歇跳过一次刷新仍能按序取到每一格', () => {
  // 合成时钟。三个起始相位都跳过每三次刷新中的一次，最长间隔 33.4 ms。
  for (const { start, count, fps } of [manifest.actions[1], manifest.actions[19], ...manifest.transitions]) {
    const expected = manifest.cellMap.slice(start, start + count)
    for (let phase = 0; phase < 3; ++phase) {
      const played = new Set()
      const reversed = new Set()
      for (let tick = 0; tick * fps < 60 * count; ++tick) {
        if (tick % 3 === phase) continue
        const offset = Math.floor(tick * fps / 60)
        played.add(manifest.cellMap[start + offset])
        reversed.add(manifest.cellMap[start + count - 1 - offset])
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
  assert(paw(151).count < 100)
  for (let i = 153; i < 156; ++i) assert(paw(i).y > paw(i+1).y + 5)
  assert(paw(156).count > 300 && Math.abs(paw(156).y - eyes(156).y) < 12)
  assert(eyes(156).count > 90 && eyes(157).count === 0)
  assert(paw(161).y > paw(156).y + 25 && paw(162).count < 100)
  for (let i = 151; i <= 174; ++i) {
    const seat = im => im.data.subarray(192 * 256 * 4)
    assert(seat(frames[95]).equals(seat(frames[i])), 'fixed hind paws on tile ' + i)
  }
})

test('wash licks the forepaws and presses both ears down while covering both eyes', () => {
  assert(landmark(164, 108, 119, 140, 155, tongue).count > 70)
  for (const [left, right] of [[28, 75], [179, 226]]) {
    const ear = i => landmark(i, left, 26, right, 73, violet).count
    assert(ear(165) > 550 && ear(167) === 0 && ear(168) > 200 && ear(169) === 0 && ear(171) > 550)
  }
  // Stay below the forehead freckles on the bowed head.
  for (const [left, right] of [[77, 115], [136, 174]]) {
    assert(landmark(164, left, 114, right, 142, amber).count > 24)
    assert(landmark(169, left, 114, right, 142, lilac).count > 400)
    assert.equal(landmark(169, left, 114, right, 142, amber).count, 0)
  }
})

test('stretch sends both front paws along the floor and opens a large pink yawn', () => {
  const near = i => landmark(i, 143, 218, 195, 251, peach)
  const far = i => landmark(i, 204, 218, 251, 251, peach)
  const mouth = i => landmark(i, 144, 112, 213, 197, tongue)
  assert(near(178).x + 24 < near(181).x && far(178).x + 10 < far(181).x)
  assert(near(181).count > 175 && far(181).count > 225)
  assert(mouth(179).count < 60 && mouth(181).count > 440 && !mouth(183).count)
})

test('roll turns over a pale belly and four pink soles, then regains the seat', () => {
  for (const [left, top, right, bottom] of [
    [30, 107, 89, 170], [158, 107, 210, 170], [40, 43, 114, 106], [121, 43, 194, 106]
  ]) {
    assert(landmark(193, left, top, right, bottom, peach).count > 400)
  }
  assert(landmark(193, 92, 80, 142, 147, lilac).count > 1000)
  assert(landmark(193, 75, 188, 155, 250, gold).count > 1100, 'upside-down horns')
  for (const i of [162, 174, 186, 198, 210]) assert(frames[i].data.equals(frames[95].data))
})

test('flutter reaches above, out and down on both sides and lifts the feet inside the cell', () => {
  for (const [left, right] of [[16, 54], [202, 240]]) {
    const high = i => landmark(i, left, 33, right, 95, violet).count
    const low = i => landmark(i, left, 160, right, 207, violet).count
    assert(high(202) > 400 && low(204) > 600 && high(206) > 650 && low(207) > 400)
    assert(landmark(205, left, 96, right, 139, violet).count > 500)
  }
  assert(!landmark(205, 0, 215, 256, 251, () => true).count)
})

test('sneeze tips up, snaps forward, sprays gold across the chest, then stares', () => {
  const mouth = i => landmark(i, 123, 62, 193, 201, tongue)
  const stars = i => landmark(i, 86, 185, 190, 243, gold)
  assert(mouth(216).y + 80 < mouth(217).y)
  assert(!stars(216).count && stars(217).count > 600 && stars(219).count > 340 && !stars(221).count)
  assert(stars(217).x > stars(218).x && stars(218).x > stars(219).x)
  assert(stars(217).y < stars(219).y && landmark(222, 84, 65, 195, 131, amber).count > 100)
})

test('only the two short bursts change colors and neither adds a single hit pixel', () => {
  const front = newActions()
  const unlit = performances(front[0], front[5], false)
  const changed = []
  for (const [offset, frame] of unlit.entries()) {
    const index = 151 + offset
    const a = finalize(frame, 'unlit ' + index).data
    const b = frames[index].data
    if (a.equals(b)) continue
    changed.push(index)
    for (let p = 0; p < a.length; p += 4) {
      if (a.readUInt32LE(p) === b.readUInt32LE(p)) continue
      assert(a[p+3] === 255 && b[p+3] === 255, 'changed alpha or transparent fur on tile ' + index)
    }
  }
  assert.deepEqual(changed, [157, 158, 159, 160, 217, 218, 219, 220])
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
  // Compare uncompressed bytes because different zlib builds can encode differently.
  assert(rebuilt.atlas.data.equals(atlas.data), 'atlas needs repacking')
  assert(rebuilt.portrait.data.equals(portrait.data), 'portrait needs repacking')
})
