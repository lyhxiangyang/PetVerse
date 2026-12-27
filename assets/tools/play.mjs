// Additional key art is kept at the resolution of the transparent source
// sheets. Everything below runs at pack time, never in the native players.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { decode, surface, tile } from './png.mjs'
import { joint, over, place } from './motion.mjs'

const clamp = x => Math.min(1, Math.max(0, x))
const ramp = (v, from, to) => clamp((v - from) / (to - from))
const band = (v, center, inner, outer) => ramp(Math.abs(v - center), outer, inner)
const cycle = draw => Array.from({ length: 8 }, (_, i) => draw(i))
const bend = (src, map) => place(src, 0, 0, 0, 0, 0, 256, map)

function sheet(file, width, height) {
  const image = decode(readFileSync(new URL('../source/' + file, import.meta.url)), false)
  assert.deepEqual([image.width, image.height], [width, height])
  return image
}

// Integrate coverage over each output pixel in premultiplied alpha. The
// reference sheets have a trace of colored haze outside the silhouettes.
function cut(src, [left, top, right, bottom], scale, dx, dy) {
  const out = surface(256, 256)
  for (let y = 0, p = 0; y < 256; y++) for (let x = 0; x < 256; x++, p += 4) {
    const x0 = Math.max(left, left + (x - dx) / scale)
    const y0 = Math.max(top, top + (y - dy) / scale)
    const x1 = Math.min(right, left + (x + 1 - dx) / scale)
    const y1 = Math.min(bottom, top + (y + 1 - dy) / scale)
    let a = 0, r = 0, g = 0, b = 0
    for (let j = Math.floor(y0); j < y1; ++j) for (let i = Math.floor(x0); i < x1; ++i) {
      const q = (j * src.width + i) * 4
      if (src.data[q + 3] < 16) continue
      const w = (Math.min(x1, i + 1) - Math.max(x0, i)) * (Math.min(y1, j + 1) - Math.max(y0, j))
      const weight = src.data[q + 3] * w
      a += weight
      r += weight * src.data[q]
      g += weight * src.data[q+1]
      b += weight * src.data[q+2]
    }
    const alpha = Math.round(a * scale * scale)
    if (alpha < 5) continue
    out.data.set([Math.round(r / a), Math.round(g / a), Math.round(b / a), alpha], p)
  }
  return out
}

function ground(src) {
  let y = 255
  while (y && !src.data.subarray(y * 1024, (y + 1) * 1024).some((v, i) => i % 4 === 3 && v >= 128)) --y
  assert(Math.abs(250 - y) <= 3, 'unregistered ground pose')
  return place(src, 0, 0, 0, 250 - y)
}

// A softly antialiased four-point glint. No post-processing or lights in
// the player, and no glow beyond the small local silhouette.
function glint(frame, cx, cy, radius) {
  if (radius < 1) return
  const layer = surface(256, 256)
  for (let y = cy - radius; y <= cy + radius; y++) for (let x = cx - radius; x <= cx + radius; x++) {
    const u = Math.abs(x - cx), v = Math.abs(y - cy)
    const d = u + v + 3 * u * v / radius
    const a = Math.round(255 * clamp((radius + .5 - d) / 1.5))
    if (a) layer.data.set([255, 205 + 43 * (1 - d / radius), 101 + 117 * (1 - d / radius), a], (256 * y + x) * 4)
  }
  over(frame, layer)
}

// Isolate the gold tip of the original standing tail from the purple fur.
// Reuse it as a tiny floating star, with the same material as the portrait.
function tailStar(source) {
  const tip = tile(source, 0)
  for (let p = 0; p < tip.data.length; p += 4) {
    if (tip.data[p] - tip.data[p + 2] < 30) tip.data.writeUInt32LE(0, p)
  }
  return cut(tip, [12, 57, 48, 94], .56, 1, 1)
}

// Move the head, ear and tail around their own pivots. Sampling once keeps
// the fur and highlights clean where the two silhouettes meet.
function turn(x, y, ox, oy, degrees) {
  const a = Math.PI * degrees / 180
  const c = Math.cos(a), s = Math.sin(a)
  return [ox + (x - ox) * c + (y - oy) * s, oy - (x - ox) * s + (y - oy) * c]
}

function look(front, back, i) {
  const tilt = [-4, -10, -5, 2, 5, 0, 7, 1][i]
  const pose = i >= 2 && i < 6 ? back : front
  return bend(pose, (x, y) => {
    const neck = ramp(y, 200, 152) * ramp(x, 71, 106)
    const ear = band(x, 113, 10, 34) * ramp(y, 117, 87)
    const tail = ramp(x, 96, 69) * ramp(y, 177, 147)
    const [u, v] = turn(x, y, 162, 126, tilt * neck)
    const [ex, ey] = turn(u, v, 116, 105, [0, -6, -3, 1, 5, -2, 3, 1][i] * ear)
    return turn(ex, ey, 55, 153, [0, 4, 3, 1, -4, -3, -2, 0][i] * tail)
  })
}

function play(ready, tap, i) {
  const struck = i === 3 || i === 4
  const lift = [-9, -5, 0, 0, -1, 2, 0, -6][i]
  const out = bend(struck ? tap : ready, (x, y) => {
    const paw = band(x, 181, 9, 26) * ramp(y, 139, 155) * ramp(y, 193, 163)
    const tail = ramp(x, 174, 190) * ramp(y, 215, 149)
    const head = ramp(x, 179, 148) * ramp(y, 177, 145)
    const [u, v] = turn(x, y, 121, 127, [-5, -2, 1, 3, 4, -2, -5, -3][i] * head)
    return [u - [1, 1, 0, 0, 4, 6, 3, 1][i] * tail,
      v + paw * lift + tail * [3, 1, 0, 0, 5, 8, 3, -1][i]]
  })
  if (i >= 3 && i <= 5) {
    glint(out, 203 + i, 96 - 2 * (i - 3), [5, 9, 4][i - 3])
    glint(out, 223 + i, 108 - 3 * (i - 3), [2, 5, 3][i - 3])
  }
  return out
}

function rest(drowsy, asleep, i) {
  const sleeping = i >= 2 && i < 7
  const lift = [-9, -2, 1, -1, -3, -2, 0, -4][i]
  const body = joint(sleeping ? asleep : drowsy, 175, 212, sleeping ? 0 : lift * .4,
    (x, y) => Math.min((234 - y) / 22, (x - 48) / 44), lift)
  return joint(body, 73, 191, [0, 2, 4, 2, -1, -2, 0, 4][i],
    (x, y) => Math.min((113 - x) / 28, (211 - y) / 19))
}

function peek(src, i) {
  // The ear and chin come around the corner. The two small gripping paws
  // stay attached to x=0 while the rest of the animal is occluded.
  const reveal = [105, 111, 132, 157, 168, 159, 135, 113][i]
  const offset = 240 - reveal
  const bob = [7, 4, -1, -5, -6, -3, 2, 6][i]
  const head = joint(src, 144, 151, [-3, -2, 0, 3, 4, 3, 0, -2][i], (x, y) => (180 - y) / 25)
  const out = surface(256, 256)
  over(out, place(head, offset, 0, 0, bob), (x, y) => {
    const u = x + offset, v = y - bob
    const chin = 169 - .003 * (u - 157) ** 2
    const shoulder = 154 + Math.sqrt(Math.max(0, 49 ** 2 - (u - 92) ** 2))
    return (Math.max(chin, shoulder) - v) / 2
  })
  for (const [cy, top] of [[128, true], [177, false]]) {
    const shift = top ? 5 + bob : -4 + Math.round(bob * .4)
    over(out, place(src, 59, cy, 0, cy + shift),
      (x, y) => (17 - Math.hypot(x - 7, (y - cy - shift) * .9)) / 2)
  }
  return out
}

function climb(high, low, i) {
  // The core pauses on beats 0 and 4, then drops the window. The paw that
  // stays on the edge slides UP in the tile as its partner reaches down.
  const extended = i < 2 || i >= 6
  const upper = [78, 71, 65, 75, 81, 76, 69, 60][i]
  const lower = [143, 135, 121, 114, 123, 133, 143, 149][i]
  const release = [0, 8, 12, 5][i % 4]
  const bob = [0, 2, 5, 3, 0, -2, -4, -3][i]
  return bend(extended ? low : high, (x, y) => {
    // Keep each palm rigid. The forearms share the displacement in
    // between while the nearer knee changes from bent to outstretched.
    const t = ramp(y, upper + 12, lower - 12)
    const arm = ramp(x, 30 + 18 * t, 13)
    const du = (extended ? 78 : 71) - upper
    const dl = (extended ? 141 : 124) - lower
    const wrists = arm * ramp(y, upper - 38, upper - 13) * ramp(y, lower + 42, lower + 14)
    const free = arm * band(y, i < 4 ? upper : lower, 15, 33)
    const brace = ramp(x, 64, 18) * ramp(y, 155, 169)
    const tail = ramp(x, 95, 136) * ramp(y, 75, 122)
    return [x + 54 + 10 * brace - release * free,
      y + (du * (1 - t) + dl * t) * wrists + bob * (wrists - 1 + 1.8 * tail)]
  })
}

function hang(src, star, i) {
  const phase = i * Math.PI / 4
  const swing = Math.sin(phase)
  const bounce = 1 - Math.cos(phase * 2)
  const out = bend(src, (x, y) => {
    const arms = ramp(Math.abs(x - 128), 35, 41) * ramp(y, 76, 23)
    const hips = ramp(y, 95, 184)
    const foot = ramp(y, 164, 193) * band(x, 125, 32, 43)
    const tail = ramp(x, 156, 172) * ramp(y, 161, 193)
    // Stop the wing mask in the gap above the moving tail.
    const wing = ramp(Math.abs(x - 127), 45, 57) * ramp(y, 99, 110) * ramp(y, 159, 150)
    const dx = swing * (hips * 7 + tail * 6)
    const dy = 21 * arms - bounce * (1 - arms) + 5 * swing * foot * Math.sign(x - 124) + 6 * tail * Math.cos(phase)
    return turn(x - dx, y + dy, x < 128 ? 92 : 163, 120, Math.sign(x - 128) * 5 * wing * swing)
  })
  over(out, place(star, 11, 11, 30 + 3 * swing, 37 - 6 * swing, 16 * swing))
  glint(out, 20, 19, [2, 4, 6, 4, 2, 0, 0, 0][i])
  glint(out, 220, 26, [4, 2, 0, 2, 5, 9, 12, 8][i])
  glint(out, 231, 44, [0, 0, 0, 0, 0, 2, 4, 2][i])
  return out
}

export function extraActions(source) {
  const floor = sheet('ground.png', 1536, 1024)
  const edges = sheet('edges.png', 1254, 1254)
  const star = tailStar(source)
  const front = ground(cut(floor, [0, 0, 515, 490], .458, 6, 36))
  const back = ground(cut(floor, [515, 0, 1030, 490], .458, 8, 36))
  const ready = ground(cut(floor, [1030, 0, 1536, 490], .485, 4, 25))
  const tap = ground(cut(floor, [0, 500, 495, 1024], .485, 0, 20))
  const drowsy = ground(cut(floor, [495, 500, 1006, 1024], .461, 9, 54))
  const asleep = ground(cut(floor, [1006, 500, 1536, 1024], .461, 7, 51))
  const overhead = cut(edges, [0, 0, 627, 620], .3945, 4, 0)
  const corner = cut(edges, [627, 0, 1254, 620], .439, 0, 14)
  const high = cut(edges, [0, 627, 627, 1254], .392, 4, 7)
  const low = cut(edges, [627, 627, 1254, 1254], .392, 4, 2)
  return [
    ...cycle(i => look(front, back, i)),
    ...cycle(i => play(ready, tap, i)),
    ...cycle(i => rest(drowsy, asleep, i)),
    ...cycle(i => peek(corner, i)),
    ...cycle(i => climb(high, low, i)),
    ...cycle(i => hang(overhead, star, i))
  ]
}
