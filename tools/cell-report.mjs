// Shared by exact 104pt sprite checks. Decode only the bounded bytes from
// the checked file, and constrain dimensions before allocating image data.
import assert from 'node:assert/strict';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { decode } from '../assets/tools/png.mjs';

export function readCell(file, name, group, mac, side) {
  try {
    return decode(readRegular(file, 8), false, (w, h) => {
      assert.ok(w === h && (w === 104 || (mac && w === 208)) && (!side || side === w),
        'expected consistent, unmirrored 104pt ' + group + ' cells');
    });
  } catch (error) {
    throw new Error(name + ': ' + (error.syscall ? error.code : error.message));
  }
}

export function premultiply({ data }) {
  const out = Buffer.alloc(data.length);
  for (let i = 0; i < out.length; i += 4) {
    const alpha = out[i + 3] = data[i + 3];
    for (let c = 0; c < 3; c++) out[i + c] = Math.round(data[i + c] * alpha / 255);
  }
  return out;
}

// Integrate pixel coverage within one isolated square cell. Compare in
// premultiplied space so invisible RGB cannot become a marker.
const scaled = new WeakMap();
export function reference(cell, side) {
  if (!scaled.has(cell)) scaled.set(cell, new Map());
  const sizes = scaled.get(cell);
  if (sizes.has(side)) return sizes.get(side);
  const src = premultiply(cell), n = cell.width;
  const out = Buffer.alloc(side * side * 4);
  const weights = Array.from({ length: side }, (_, p) => {
    const lo = p * n, hi = lo + n, taps = [];
    for (let i = Math.floor(lo / side); i * side < hi; i++) {
      taps.push([i, Math.min(hi, (i + 1) * side) - Math.max(lo, i * side)]);
    }
    return taps;
  });
  let dst = 0;
  for (const rows of weights) {
    for (const cols of weights) {
      const sums = [0, 0, 0, 0];
      for (const [y, h] of rows) {
        for (const [x, w] of cols) {
          const offset = (y * n + x) * 4;
          for (let c = 0; c < 4; c++) sums[c] += w * h * src[offset + c];
        }
      }
      for (const sum of sums) out[dst++] = Math.round(sum / (n * n));
    }
  }
  sizes.set(side, out);
  return out;
}
