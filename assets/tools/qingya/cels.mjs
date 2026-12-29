import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { finalize } from '../pack.mjs'
import { copy, decode, surface } from '../png.mjs'

export const cell = 256, baseline = 250
const side = { width: 1774, height: 887, columns: 4, rows: 2, edges: [0, 435, 887] }
const stride = (x, y, bottom = baseline + 1) => [x, y, 128, bottom]

// [source x, source y, optional target x, target y] in pixel edges, relative
// to the isolated slot. The lowest support ends at row 250 (alpha >= 128).
export const sheets = [
  {
    name: 'home', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [8, 13], grounded: true,
    anchors: [
      [220, 414], [213, 414], [205, 414],
      [220, 406], [212, 406], [213, 407],
      [228, 402], [219, 402], [214, 402]
    ]
  },
  {
    // The dangling boots run through y=421 and y=842. Cut in the clear
    // gaps above the next sprouts, then register the swing by the hood.
    name: 'air', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 430, 850, 1254], grounded: [0],
    // Match the seated pose on pickup, allowing room for the legs to extend.
    scale: i => i === 0 ? [8, 13] : i === 1 ? [3, 5] : [29, 50],
    anchors: [
      [217, 393], [206, 416, 134, 245], [208, 422, 132, 246],
      [221, 420, 132, 245], [203, 424, 132, 245], [206, 424, 132, 245],
      [188, 149, 126, 99], [188, 147, 118, 102], [201, 139, 110, 96]
    ]
  },
  {
    // Follow the shaft horizontally and the canopy tip vertically. The
    // first three cels put the handle on the opposite side of the face.
    name: 'glide', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 408, 824, 1254], mirror: [0, 1, 2], threshold: 40,
    scale: i => i < 3 ? [5, 8] : [3, 5],
    anchors: [
      [145, 24, 165, 11], [147, 14, 156, 6], [166, 17, 151, 7],
      [231, 14, 147, 7], [226, 13, 148, 7], [226, 15, 150, 6],
      [244, 23, 151, 5], [229, 20, 152, 6], [208, 20, 152, 4]
    ]
  },
  {
    name: 'splash', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [5, 8], grounded: [0, 1, 3, 4, 5, 6, 7, 8],
    anchors: [
      [224, 406], [207, 405], [190, 364, 136, 219],
      [228, 392], [209, 392], [202, 392],
      [229, 383], [210, 383], [207, 386]
    ]
  },
  {
    // The rising droplet in bud[3] starts above the nominal row boundary.
    name: 'bud', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 407, 836, 1254], scale: () => [9, 16], grounded: true,
    anchors: [
      [231, 401], [222, 401], [218, 401],
      [231, 412], [222, 412], [218, 412],
      [231, 401], [222, 401], [218, 401]
    ]
  },
  {
    // In the two sleeping drawings the tip of the folded umbrella rests
    // slightly lower than the boots. Preserve it as the contact point.
    name: 'rest', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [9, 16], grounded: true, mirror: [2],
    anchors: [
      [231, 400], [220, 400], [208, 400],
      [227, 396], [214, 396], [219, 399],
      [233, 397], [214, 397], [208, 399]
    ]
  },
  {
    // Keep the hips over the supporting boot. The opposite leading leg
    // comes from step, not a repeat of the same stride or a flipped face.
    ...side, name: 'walk', scale: () => [3, 5], grounded: true,
    anchors: [
      null, null, null, null,
      stride(239, 424), stride(242, 425), stride(241, 428), null
    ]
  },
  {
    ...side, name: 'run', scale: () => [5, 8], grounded: [5, 6],
    anchors: [
      null, null, null, null,
      stride(229, 372, 221), stride(223, 421), stride(218, 421), null
    ]
  },
  {
    ...side, name: 'step', scale: () => [3, 5], grounded: [0, 1, 2, 3, 5, 6, 7],
    anchors: [
      stride(238, 417), stride(241, 418), stride(237, 418), stride(236, 417),
      stride(226, 379, 229), stride(221, 421), stride(219, 421), stride(220, 422)
    ]
  },
  {
    ...side, name: 'middle', scale: () => [10, 17], grounded: [0, 1, 2, 3, 4, 6, 7],
    anchors: [
      stride(252, 424), stride(226, 423), stride(247, 424), stride(246, 425),
      stride(247, 432), stride(222, 392, 234), stride(224, 433), stride(225, 433)
    ]
  },
  {
    name: 'land', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 433, 836, 1254], grounded: [1, 2, 3, 4, 5, 6, 7, 8],
    scale: i => i === 0 ? [10, 17] : i < 6 ? [8, 13] : [9, 16],
    anchors: [
      [214, 414, 124, 245], [194, 411], [181, 411.75],
      [235, 372], [203, 372], [192, 372],
      [232, 398], [216, 401], [207, 400]
    ]
  },
  {
    name: 'greet', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [4, 7], grounded: true,
    anchors: [
      [225, 394], [218, 394], [213, 394],
      [225, 394], [218, 394], [213, 394],
      [225, 394], [218, 394], [213, 394]
    ]
  },
  {
    // Neither the held palm nor the foreshortened high five moves the root.
    name: 'palm', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [9, 16], grounded: true,
    anchors: Array.from({ length: 9 }, () => [220, 398])
  },
  {
    name: 'turn', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 423, 836, 1254], grounded: true,
    scale: i => i < 3 ? [3, 5] : i < 6 ? [8, 13] : [10, 17],
    anchors: [
      [212, 412], [209, 411, 132, 251], stride(208, 405),
      stride(222, 402), [203, 399], [204, 395],
      [225, 396], [215, 396], [207, 400]
    ]
  },
  {
    name: 'play', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 401, 828, 1254], scale: () => [16, 25], grounded: true,
    anchors: [
      [217, 384], [214, 384], [209, 383],
      [231, 403], [218, 403], [211, 403],
      [236, 398], [216, 399], [209, 399]
    ]
  },
  {
    name: 'post', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [9, 16], grounded: true,
    anchors: [
      [229, 399], [213, 399], [217, 399],
      [230, 400], [214, 401], [217, 401],
      [229, 401], [214, 401], [216, 401]
    ]
  }
]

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
function sample(src, anchor, [p, q], name, threshold, mirror, size = cell) {
  const { width, height, data } = src
  const [sx, sy, dx = 136, dy = baseline + 1] = anchor
  const out = surface(size, size)
  const ox = sx * p - (mirror ? size - dx : dx) * q, oy = sy * p - dy * q
  assert([p, q].every(v => Number.isInteger(v) && v > 0 && v <= 8192))
  assert(Number.isSafeInteger(ox) && Number.isSafeInteger(oy), name + ' subpixel anchor')
  // Test the projected extent before sampling, so cropping cannot hide a bad anchor.
  const [x0, y0, x1, y1] = bounds(src, threshold)
  assert(x0 > 0 && y0 > 0 && x1 < width && y1 < height, name + ' touches source edge')
  assert(x0 * p - ox >= 3 * q && y0 * p - oy >= 3 * q &&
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

// Decode the original once per sheet. Each cel is sampled directly from
// its own slot, including the portrait, which never passes through the atlas.
export function readSheet(source, sheet) {
  // Remove the isolated low-alpha specks before filtering. Even a single
  // nonzero output alpha can intercept a click. Keep real water droplets.
  const { name, width, height, columns, rows, anchors, scale, edges, grounded = [],
    mirror = [], threshold = 32 } = sheet
  const image = decode(readFileSync(new URL(name + '.png', source)), false, (w, h) => {
    assert.deepEqual([w, h], [width, height], name + ' dimensions')
  })
  function slot(i) {
    const x = i % columns, y = Math.floor(i / columns)
    const left = Math.floor(x * width / columns), top = edges?.[y] ?? Math.floor(y * height / rows)
    const w = Math.floor((x + 1) * width / columns) - left
    const h = (edges?.[y + 1] ?? Math.floor((y + 1) * height / rows)) - top
    return copy(surface(w, h), image, 0, 0, left, top, w, h)
  }
  return {
    frame(i) {
      const label = name + '[' + i + ']'
      const frame = sample(slot(i), anchors[i], scale(i), label, threshold, mirror.includes(i))
      const last = bounds(frame, 128)[3] - 1
      if (grounded === true || grounded.includes(i)) assert.equal(last, baseline, label + ' ground contact')
      else assert(last <= baseline - 5, label + ' too close to ground')
      return frame
    },
    portrait() {
      const src = slot(0)
      const [l, t, r, b] = bounds(src, threshold)
      return sample(src, [(l + r) / 2, (t + b) / 2, 256, 256], [6, 5], 'portrait', threshold, false, 512)
    }
  }
}
