import assert from 'node:assert/strict'
import fs from 'node:fs'
import { copy, decode, surface } from './png.mjs'

export const cell = 256, baseline = 250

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

function bounds({ width, height, data }, threshold) {
  let l = width, t = height, r = 0, b = 0
  for (let y = 0, k = 3; y < height; y++) for (let x = 0; x < width; x++, k += 4) {
    if (data[k] < threshold) continue
    l = Math.min(l, x)
    t = Math.min(t, y)
    r = Math.max(r, x + 1)
    b = Math.max(b, y + 1)
  }
  return [l, t, r, b]
}

// Each source pixel spans p units, each output pixel q. All intersections
// and premultiplied channel sums are integers. Round once to straight RGBA.
function sample(src, anchor, [p, q], name, threshold, mirror, { size = cell, contact } = {}) {
  const { width, height, data } = src
  const [sx, sy, dx = 136, dy = baseline + 1] = anchor
  const out = surface(size, size)
  const ox = sx * p - (mirror ? size - dx : dx) * q, oy = sy * p - dy * q
  assert([p, q].every(v => Number.isInteger(v) && v > 0 && v <= 8192))
  assert(Number.isSafeInteger(ox) && Number.isSafeInteger(oy), name + ' subpixel anchor')
  // Test the projected extent before sampling, so cropping cannot hide a bad anchor.
  const [x0, y0, x1, y1] = bounds(src, threshold)
  assert(x0 > 0 && y0 > 0 && x1 < width && y1 < height, name + ' touches source edge')
  // A hand or hook may meet its assigned wall, never cross or miss it.
  // Keep the gutter on every free edge, including the far side of the cell.
  assert(contact === undefined || (!mirror && ['left', 'top'].includes(contact)), name + ' invalid contact')
  const nearX = x0 * p - ox, nearY = y0 * p - oy
  assert((contact === 'left' ? nearX === 0 : nearX >= 3 * q) &&
    (contact === 'top' ? nearY === 0 : nearY >= 3 * q) &&
    x1 * p - ox <= (size - 3) * q && y1 * p - oy <= (size - 3) * q, name + ' exceeds gutter')
  const area = q * q
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const left = ox + x * q, top = oy + y * q
    const right = left + q, bottom = top + q
    let a = 0, r = 0, g = 0, b = 0
    for (let j = Math.max(0, Math.floor(top / p)); j < height && j * p < bottom; j++) {
      const h = Math.min((j + 1) * p, bottom) - Math.max(j * p, top)
      for (let i = Math.max(0, Math.floor(left / p)); i < width && i * p < right; i++) {
        const k = 4 * (j * width + i)
        if (data[k + 3] < threshold) continue
        const w = Math.min((i + 1) * p, right) - Math.max(i * p, left)
        const weight = w * h * data[k + 3]
        a += weight
        r += weight * data[k]
        g += weight * data[k + 1]
        b += weight * data[k + 2]
      }
    }
    const alpha = Math.round(a / area)
    if (alpha < 8) continue
    const t = 4 * (y * size + (mirror ? size - 1 - x : x))
    out.data[t] = Math.round(r / a)
    out.data[t + 1] = Math.round(g / a)
    out.data[t + 2] = Math.round(b / a)
    out.data[t + 3] = alpha
  }
  return finalize(out, name, .18)
}

function divisions(size, count, edges, name) {
  const cuts = edges ?? Array.from({ length: count + 1 }, (_, i) => Math.floor(i * size / count))
  assert(cuts.length === count + 1 && cuts[0] === 0 && cuts[count] === size &&
    cuts.every((v, i) => Number.isInteger(v) && (!i || v > cuts[i - 1])), name + ' invalid cuts')
  return cuts
}

// Decode the original once per sheet. Each cel is sampled directly from
// its own slot, including the portrait, which never passes through the atlas.
export function readSheet(source, sheet) {
  // Remove the isolated low-alpha specks before filtering. Even a single
  // nonzero output alpha can intercept a click. Keep real water droplets.
  const { name, width, height, columns, rows, anchors, scale, edges, xEdges, grounded = [],
    contact = [], mirror = [], threshold = 32 } = sheet
  assert.equal(anchors.length, columns * rows, name + ' slot count')
  const xs = divisions(width, columns, xEdges, name), ys = divisions(height, rows, edges, name)
  const image = decode(fs.readFileSync(new URL(name + '.png', source)), false, (w, h) => {
    assert.deepEqual([w, h], [width, height], name + ' dimensions')
  })
  function slot(i) {
    const x = i % columns, y = Math.floor(i / columns)
    const w = xs[x + 1] - xs[x], h = ys[y + 1] - ys[y]
    return copy(surface(w, h), image, 0, 0, xs[x], ys[y], w, h)
  }
  return {
    frame(i) {
      const label = name + '[' + i + ']'
      assert(Array.isArray(anchors[i]), label + ' missing or discarded anchor')
      const frame = sample(slot(i), anchors[i], scale(i), label, threshold, mirror.includes(i), { contact: contact[i] })
      const [left, top, , bottom] = bounds(frame, 128)
      if (contact[i] === 'left') assert.equal(left, 0, label + ' wall contact')
      if (contact[i] === 'top') assert.equal(top, 0, label + ' hook contact')
      const last = bottom - 1
      if (grounded === true || grounded.includes(i)) assert.equal(last, baseline, label + ' ground contact')
      else assert(last <= baseline - 5, label + ' too close to ground')
      return frame
    },
    portrait() {
      const src = slot(0)
      const [l, t, r, b] = bounds(src, threshold)
      return sample(src, [(l + r) / 2, (t + b) / 2, 256, 256], [6, 5], 'portrait', threshold, false, { size: 512 })
    }
  }
}
