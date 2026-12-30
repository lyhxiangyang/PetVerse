// Shared by exact 104pt sprite checks. Decode only the bounded bytes from
// the checked file, and constrain dimensions before allocating image data.
import assert from 'node:assert/strict';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { decode } from '../assets/tools/png.mjs';

export function readCell(file, name, group, mac, side) {
  try {
    return decode(readRegular(file, 8), false, (w, h) => {
      assert.ok(w === h && (w === 104 || (mac && w === 208)) && (!side || side === w),
        'got ' + w + 'x' + h + ' expected consistent, unmirrored 104pt ' + group + ' cells (' +
          (side ?? (mac ? '104 or 208' : 104)) + 'px)');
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

// PetView draws the panel's sprite without interpolation. A 1x panel
// captured at 2x produces exact 2x2 blocks under a separately drawn hint.
// Require exact agreement among all unmarked samples of every block.
export function doubledBody(actual, hint) {
  const pixels = new Uint32Array(actual.buffer, actual.byteOffset, actual.length / 4);
  const offsets = [0, 1, 208, 209];
  for (let y = 0; y < 208; y += 2) {
    for (let x = 0; x < 208; x += 2) {
      let first;
      for (const offset of offsets) {
        const i = y * 208 + x + offset;
        if (hint && Math.abs((i % 208 + 0.5) / 2 - hint.at[0] * 104) <= 10 &&
            Math.abs((Math.floor(i / 208) + 0.5) / 2 - hint.at[1] * 104) <= 10) continue;
        first ??= pixels[i];
        if (pixels[i] !== first) return false;
      }
    }
  }
  return true;
}

// Integrate pixel coverage within one isolated square cell. Compare in
// premultiplied space so invisible RGB cannot become a marker.
const scaled = new WeakMap();
export function reference(cell, side, mac1x = false) {
  if (!scaled.has(cell)) scaled.set(cell, new Map());
  const sizes = scaled.get(cell);
  const key = mac1x ? '104@' + side : side;
  if (sizes.has(key)) return sizes.get(key);
  const src = premultiply(cell), n = cell.width;
  const out = Buffer.alloc(side * side * 4);
  // The observed 104px Core Graphics raster aligns the first and last pixel
  // centers. Compare either at sprite size or with each sample repeated
  // twice if the independent chain overlay needs the full 208px grid.
  const scale = side / 104;
  const unit = mac1x ? 2 * (104 - 1) : side;
  const span = mac1x ? 2 * (n - 1) : n;
  const weights = Array.from({ length: side }, (_, p) => {
    const lo = mac1x ? Math.floor(p / scale) * span + (unit - span) / 2 : p * n;
    const hi = lo + span, taps = [];
    for (let i = Math.max(0, Math.floor(lo / unit)); i < n && i * unit < hi; i++) {
      taps.push([i, Math.min(hi, (i + 1) * unit) - Math.max(lo, i * unit)]);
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
      for (const sum of sums) out[dst++] = Math.round(sum / (span * span));
    }
  }
  sizes.set(key, out);
  return out;
}
