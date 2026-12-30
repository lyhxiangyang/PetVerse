// Synthetic unit-test inputs only. Choose physical indices directly, with
// no dependency on the gate's parser, resampler or marker detection.
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode, surface, tile } from '../../assets/tools/png.mjs';

const cells = new Map();
export function sourceCell(name, index) {
  const star = name.startsWith('star');
  const key = (star ? 'star' : 'qingya') + index;
  if (!cells.has(key)) {
    const path = join(import.meta.dirname, '../../assets', star ? 'starmoon' : 'qingya', 'atlas.png');
    const atlas = decode(readFileSync(path));
    // Keep only the physical cells used by the body and cue fixtures,
    // including nearby but invalid poses for the substitution tests.
    const indices = star ? [55, 58, 59, 94, 95, 96, 97, 98, 99, 100, 101, 112, 189, 196, 197, 198, 200, 238, 253, 254, 255] :
      [6, 7, 187, 202, 203, 204, 206, 214, 215, 216, 217, 218, 219];
    for (const i of indices) {
      cells.set((star ? 'star' : 'qingya') + i, tile(atlas, i));
    }
  }
  return cells.get(key);
}

// Integrate a dense subpixel grid over the fixture's output pixel.
export function raster(cell, side, mirror = false, taps = 8, aligned = false) {
  const image = surface(side, side);
  const positions = Array.from({ length: side }, (_, i) => Array.from({ length: taps }, (_, j) => {
    const u = i + (j + 0.5) / taps;
    const p = aligned ? 0.5 + (u - 0.5) * (cell.width - 1) / (side - 1) : u * cell.width / side;
    return Math.max(0, Math.min(cell.width - 1, Math.floor(p)));
  }));
  for (let y = 0; y < side; y++) {
    for (let x = 0; x < side; x++) {
      const dst = 4 * (y * side + (mirror ? side - x - 1 : x));
      const sums = [0, 0, 0];
      let alpha = 0;
      for (const row of positions[y]) {
        for (const col of positions[x]) {
          const src = 4 * (row * cell.width + col), a = cell.data[src + 3];
          alpha += a;
          for (let c = 0; c < 3; c++) sums[c] += a * cell.data[src + c];
        }
      }
      image.data[dst + 3] = Math.round(alpha / (taps * taps));
      if (alpha) for (let c = 0; c < 3; c++) image.data[dst + c] = Math.round(sums[c] / alpha);
    }
  }
  return image;
}

export function doublePixels(image) {
  const out = surface(208, 208);
  for (let y = 0; y < 208; y++) {
    for (let x = 0; x < 208; x++) {
      const src = 4 * (Math.floor(y / 2) * 104 + Math.floor(x / 2));
      out.data.writeUInt32BE(image.data.readUInt32BE(src), 4 * (y * 208 + x));
    }
  }
  return out;
}
