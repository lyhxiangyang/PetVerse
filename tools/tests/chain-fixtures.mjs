// Synthetic unit-test inputs only. Choose physical indices directly, with
// no dependency on the gate's parser, resampler or marker detection.
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode, encode, surface, tile } from '../../assets/tools/png.mjs';

export const chain = {
  api: 1, events: 100, packs: ['starmoon', 'qingya'], sizes: [96, 104],
  pair: true, repeat: true, expiry: true, timing: true, interrupt: true, hover: true,
  rewards: true, reduced: true, mirror: true, hit: true, reunion: true, answers: true, privacy: true,
};

const cells = new Map();
export function sourceCell(name, index) {
  const star = name.startsWith('star');
  const key = (star ? 'star' : 'qingya') + index;
  if (!cells.has(key)) {
    const path = join(import.meta.dirname, '../../assets', star ? 'starmoon' : 'qingya', 'atlas.png');
    const atlas = decode(readFileSync(path));
    for (const i of star ? [94, 95, 100, 112, 253, 254] : [6, 7, 202, 203, 204, 206]) {
      cells.set((star ? 'star' : 'qingya') + i, tile(atlas, i));
    }
  }
  return cells.get(key);
}

// Integrate a dense subpixel grid over the fixture's output pixel.
export function raster(cell, side, mirror = false) {
  const image = surface(side, side);
  const taps = 8;
  const positions = Array.from({ length: side }, (_, i) => Array.from({ length: taps }, (_, j) =>
    Math.floor((i + (j + 0.5) / taps) * cell.width / side)));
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

export const shapes = [
  ['star-pair', 94, 253, 95, 223, 'feather'],
  ['star-repeat', 94, 254, 95, 223, 'star'],
  ['qingya-pair', 6, 204, 128.5, 80.5, 'drop'],
  ['qingya-repeat', 6, 206, 127.5, 227.5, 'ripple'],
];

export function paint(image, [, , , u, v, kind], shift = 0) {
  const side = image.width;
  for (let row = 0; row < side; row++) {
    for (let col = 0; col < side; col++) {
      const x = 104 * ((col + 0.5) / side - u / 256) - shift;
      const y = 104 * ((row + 0.5) / side - v / 256);
      const r = Math.hypot(x, y);
      const d = kind === 'feather' ? Math.hypot((x - y) / 2, x + y) :
        kind === 'star' ? r + 1.7 * Math.sin(5 * Math.atan2(y, x)) :
        kind === 'drop' ? Math.hypot(x * 1.35, y) :
        Math.abs(Math.hypot(x, y * 1.5) - 6) * 3;
      if (d > 6) continue;
      const color = kind === 'feather' || kind === 'star' ? 0xffd451ff : 0x65e7ffff;
      image.data.writeUInt32BE(d > 4 ? 0x291539ff : color, 4 * (row * side + col));
    }
  }
  return image;
}

export function chainPictures(side = 104) {
  const result = new Map();
  for (const shape of shapes) {
    const [name, base, end] = shape;
    result.set(name + '-hint.png', encode(paint(raster(sourceCell(name, base), side), shape)));
    result.set(name + '-end.png', encode(raster(sourceCell(name, end), side)));
  }
  return result;
}
