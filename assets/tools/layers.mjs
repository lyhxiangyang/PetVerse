// Additional key art is kept at the resolution of the transparent source
// sheets. Everything below runs at pack time, never in the native players.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { decode, surface, tile } from './png.mjs'
import { over, place } from './motion.mjs'

export const clamp = x => Math.min(1, Math.max(0, x))
export const ramp = (v, from, to) => clamp((v - from) / (to - from))
export const band = (v, center, inner, outer) => ramp(Math.abs(v - center), outer, inner)
export const cycle = draw => Array.from({ length: 8 }, (_, i) => draw(i))
export const bend = (src, map) => place(src, 0, 0, 0, 0, 0, 256, map)

export function sheet(file, width, height) {
  const image = decode(readFileSync(new URL('../source/' + file, import.meta.url)), false)
  assert.deepEqual([image.width, image.height], [width, height])
  return image
}

// Integrate coverage over each output pixel in premultiplied alpha. The
// reference sheets have a trace of colored haze outside the silhouettes.
export function cut(src, [left, top, right, bottom], scale, dx, dy) {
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

export function ground(src, maxShift = 3) {
  let y = 255
  while (y && !src.data.subarray(y * 1024, (y + 1) * 1024).some((v, i) => i % 4 === 3 && v >= 128)) --y
  assert(Math.abs(250 - y) <= maxShift, 'unregistered ground pose')
  return place(src, 0, 0, 0, 250 - y)
}

// A softly antialiased four-point glint. No post-processing or lights in
// the player, and no glow beyond the small local silhouette.
export function glint(frame, cx, cy, radius) {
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
export function tailStar(source) {
  const tip = tile(source, 0)
  for (let p = 0; p < tip.data.length; p += 4) {
    if (tip.data[p] - tip.data[p + 2] < 30) tip.data.writeUInt32LE(0, p)
  }
  return cut(tip, [12, 57, 48, 94], .56, 1, 1)
}

// Move the head, ear and tail around their own pivots. Sampling once keeps
// the fur and highlights clean where the two silhouettes meet.
export function turn(x, y, ox, oy, degrees) {
  const a = Math.PI * degrees / 180
  const c = Math.cos(a), s = Math.sin(a)
  return [ox + (x - ox) * c + (y - oy) * s, oy - (x - ox) * s + (y - oy) * c]
}
