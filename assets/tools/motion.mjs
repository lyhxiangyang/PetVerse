// Sprite coordinates are in 256 px cells, y points down. Only the individual
// articulated layers rotate. The body, moon and eye proportions stay fixed.
import { surface, tile } from './png.mjs'

const clamp = x => Math.min(1, Math.max(x, 0))
const radians = degrees => degrees * Math.PI / 180
const blank = () => surface(256, 256)

// Sample a rigid layer with bilinear weights in premultiplied alpha. Store
// straight RGBA for PNG so edge hairs survive both native compositors.
export function place(src, x, y, tx, ty, angle = 0, size = 256, map) {
  const dst = surface(size, size)
  const c = Math.cos(radians(angle)), s = Math.sin(radians(angle))
  const { data, width, height } = src
  for (let j = 0, p = 0; j < size; j++) {
    for (let i = 0; i < size; i++, p += 4) {
      let u = (i - tx) * c + (j - ty) * s + x
      let v = (j - ty) * c - (i - tx) * s + y
      if (map) [u, v] = map(u, v)
      if (u < 0 || v < 0 || u >= width - 1 || v >= height - 1) continue
      const left = Math.floor(u), top = Math.floor(v)
      let a = 0, r = 0, g = 0, b = 0
      for (let yy = 0; yy < 2; yy++) for (let xx = 0; xx < 2; xx++) {
        const q = ((top + yy) * width + left + xx) * 4
        const weight = data[q + 3] * (xx ? u - left : 1 - u + left) * (yy ? v - top : 1 - v + top)
        a += weight
        r += data[q] * weight
        g += data[q + 1] * weight
        b += data[q + 2] * weight
      }
      if (a < 3) continue
      dst.data[p] = Math.round(r / a)
      dst.data[p + 1] = Math.round(g / a)
      dst.data[p + 2] = Math.round(b / a)
      dst.data[p + 3] = Math.round(a)
    }
  }
  return dst
}

// A soft seam inside the fur lets adjoining layers overlap at the joint.
// Outside the mask the reference pixels (including the feet) are untouched.
export function joint(src, x, y, angle, mask, dy = 0) {
  if (!angle && !dy) return src
  const out = place(src, x, y, x, y + dy, angle)
  return stitch(src, out, mask)
}

// Replace a region of the base with a new drawing. The output owns its
// pixels, so it can be a posed layer from place() or an independent cut.
export function stitch(src, out, mask) {
  const a = src.data, b = out.data
  for (let p = 0; p < b.length; p += 4) {
    const m = clamp(mask((p / 4) % 256, Math.floor(p / 1024)))
    if (m === 1) continue
    if (!m) {
      b.writeUInt32LE(a.readUInt32LE(p), p)
      continue
    }
    const wa = (1 - m) * a[p + 3], wb = m * b[p + 3], alpha = wa + wb
    if (alpha < 3) b.writeUInt32LE(0, p)
    else {
      for (let k = p; k < p + 3; k++) b[k] = Math.round((wa * a[k] + wb * b[k]) / alpha)
      b[p + 3] = Math.round(alpha)
    }
  }
  return out
}

export function over(dst, src, opacity = () => 1, light = 1) {
  const a = dst.data, b = src.data
  for (let p = 0; p < a.length; p += 4) {
    if (!b[p + 3]) continue
    const fore = b[p + 3] * clamp(opacity((p / 4) % 256, Math.floor(p / 1024)))
    if (!fore) continue
    const back = a[p + 3] * (1 - fore / 255)
    const alpha = fore + back
    if (alpha < 3) continue
    for (let k = p; k < p + 3; k++) a[k] = Math.round((b[k] * light * fore + a[k] * back) / alpha)
    a[p + 3] = Math.round(alpha)
  }
}

function seated(portrait) {
  const out = blank()
  for (let y = 0, p = 0; y < 256; y++) for (let x = 0; x < 256; x++, p += 4) {
    const q = (y * 512 + x) * 8
    const src = portrait.data
    const sum = k => src[q+k] + src[q+4+k] + src[q+2048+k] + src[q+2052+k]
    const alpha = sum(3)
    if (alpha < 12) continue
    for (let k = 0; k < 3; ++k) {
      let v = 0
      for (const i of [q, q+4, q+2048, q+2052]) v += src[i+k] * src[i+3]
      out.data[p+k] = Math.round(v / alpha)
    }
    out.data[p+3] = Math.round(alpha / 4)
  }
  return place(out, 0, 0, 0, 2)
}

const tail = (src, angle) => joint(src, 70, 138, angle,
  (x, y) => Math.min((108 - x) / 15, (158 - y - Math.max(0, x - 48) * .8) / 15))

function stand(src, i) {
  const breathed = joint(src, 0, 0, 0, (x, y) => (199 - y) / 35, [0, -1, -2, -1][i])
  const ear = joint(breathed, 128, 117, [0, -4, -1, 1][i],
    (x, y) => Math.min((x - 97) / 7, (148 - x) / 11, (126 - y) / 12, (y - 62) / 8))
  return tail(ear, [0, 1.5, 3, 1][i])
}

function sit(src, i) {
  const chest = joint(src, 0, 0, 0, (x, y) => (195 - y) / 27, [0, -1, -3, -2][i])
  const head = joint(chest, 125, 125, [0, -.6, -1.2, -.4][i], (x, y) => (130 - y) / 20)
  return joint(head, 84, 134, [0, 1.4, 2.3, 1.1][i],
    (x, y) => Math.min((89 - x) / 22, (y - 102) / 12, (176 - y) / 12))
}

function held(src, i) {
  const t = Math.sin(i * 2 * Math.PI / 5)
  const loose = joint(src, 154, 182, -3.5 * t, (x, y) => Math.min((y - 176) / 21, (x - 92) / 15))
  return joint(loose, 102, 185, 6 * Math.sin((i - 1) * 2 * Math.PI / 5),
    (x, y) => Math.min((y - 118 - 21 * clamp((x - 65) / 20)) / 10, (113 - x) / 17, (210 - y) / 12))
}

function glide(keys, i) {
  const wing = keys[[10, 10, 11, 12, 13, 13, 12, 11][i]]
  const lift = [1, 2, 3, 2, 0, -2, -3, -1][i]
  return place(wing, 0, 0, 0, lift)
}

// Clock and velocity are independent in the player. At 96 points, the core
// travels 80 pt/s. Each stance tick cancels that displacement on the atlas.
const strideTick = 80 * 256 / (96 * 24)
const pawX = [48, 64, 78, 46]

function leg(parts, phase, hind, far) {
  const ground = phase <= 5
  const swing = (phase - 5) / 5
  const travel = ground ? 2.5 - phase : -2.5 * Math.cos(Math.PI * swing)
  const lift = ground ? 0 : Math.sin(Math.PI * swing) * (hind ? 14 : 18)
  const bent = !ground && (hind ? phase < 8 : phase >= 8)
  const part = hind ? (bent ? 3 : 0) : (bent ? 2 : 1)
  const x = (hind ? (far ? 102 : 62) : (far ? 194 : 155)) + strideTick * travel
  const y = (hind ? (far ? 245 : 248) : 250) - lift
  const angle = -Math.atan2(strideTick * travel, 72) * 180 / Math.PI + [0, 0, 22, -14][part]
  const layer = place(parts[part], pawX[part], 112, x, y, angle)
  // Register the actual rotated paw pad, not the corner of the sprite.
  let sole = 255
  while (sole > 0) {
    let pixels = 0
    for (let i = 0; i < 256; ++i) if (layer.data[(sole * 256 + i) * 4 + 3] > 120) ++pixels
    if (pixels > 3) break
    sole--
  }
  let total = 0, weight = 0
  for (let row = sole - 2; row <= sole; row++) for (let col = 0; col < 256; col++) {
    const a = layer.data[(row * 256 + col) * 4 + 3]
    total += a * col
    weight += a
  }
  const dx = Math.round(x - total / weight)
  return place(parts[part], pawX[part], 112, x + dx, y + Math.round(y) - sole, angle)
}

function walk(keys, parts, i) {
  const phase = Math.sin(i * Math.PI / 5)
  const dst = blank()
  const body = tail(place(keys[18], 0, 0, 0, -Math.round(4 * phase * phase)), 4.5 * phase)
  over(dst, leg(parts, (i + 8) % 10, true, true), undefined, .77)
  over(dst, leg(parts, (i + 5) % 10, false, true), undefined, .82)
  over(dst, body)
  over(dst, leg(parts, (i + 3) % 10, true, false), (x, y) => (y - 162) / 20)
  over(dst, leg(parts, i, false, false), (x, y) => (y - 159) / 21)
  return dst
}

export function animate(source, portrait) {
  // The lower-right 2 x 2 block is reserved for the 512 px portrait.
  const keys = Array.from({ length: 20 }, (_, i) => tile(source, i < 16 ? i : i + 2))
  const parts = [0, 1, 2, 3].map(i => tile(keys[19], i, 128))
  const seat = seated(portrait)
  const cycle = (n, draw) => Array.from({ length: n }, (_, i) => draw(i))
  return [
    ...cycle(4, i => stand(keys[0], i)),
    ...cycle(4, i => sit(seat, i)),
    ...cycle(10, i => walk(keys, parts, i)),
    ...[1, 2, 3, 3, 2, 4, 1].map((k, i) => tail(keys[k], [1, 3, 4, 2, 0, -2, -1][i])),
    ...cycle(5, i => held(keys[5], i)),
    ...keys.slice(6, 10),
    ...cycle(8, i => glide(keys, i)),
    ...keys.slice(14, 18), keys[0]
  ]
}
