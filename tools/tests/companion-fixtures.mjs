// Synthetic examples for the verifier only. Choose physical cells directly,
// without asking the parser, native renderer or validator for an answer.
import { encode } from '../../assets/tools/png.mjs';
import { doublePixels, raster, sourceCell } from './cell-fixtures.mjs';

export const companion = {
  api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  autonomous: true, cross: true, return: true, pat: true, catch: true, lift: true, pop: true,
  demo: true, listen: true, replay: true, double: true, drag: true, timing: true, stale: true,
  interrupt: true, exclusive: true, capability: true, mirror: true, privacy: true, reduced: true,
};

export function alignedBody(role, index, left) {
  const image = raster(sourceCell(role, index), 104, left, 32, true);
  for (let i = 0; i < image.data.length; i += 4) {
    if (image.data[i + 3] < 8) image.data.writeUInt32BE(0, i);
  }
  return image;
}

export function body(role, index, left, side = 104, doubled = false) {
  if (doubled) return doublePixels(alignedBody(role, index, left));
  // 256/104 and 256/208 reduce to 32/13 and 16/13 respectively.
  return raster(sourceCell(role, index), side, left, side === 104 ? 32 : 16);
}

export function draw(image, phase, left, { dx = 0, dy = 0, filled = [0, 1] } = {}) {
  const { width: side, data } = image;
  const dark = 0x3c2557ff, light = 0xfff8deff, gold = 0xffc342ff;
  for (let row = 0; row < side; row++) for (let col = 0; col < side; col++) {
    const x = 104 * ((col + 0.5) / side - (left ? 0.45 : 0.55)) - dx;
    const y = 104 * ((row + 0.5) / side - 0.72) - dy;
    const r = Math.hypot(x, y), offset = 4 * (row * side + col);
    if (r > 10) continue;
    if (phase === 'bubble') {
      if (r > 8.8) continue;
      if (r > 7.9 || (r < 6.6 && r >= 6.1)) data.writeUInt32BE(dark, offset);
      else if (r >= 6.6) data.writeUInt32BE(y > 2 ? 0xd9aeffff : 0x9feaffff, offset);
      else if (Math.hypot(x + 2.8, y + 3.2) < 1.5) data.writeUInt32BE(0xffffffff, offset);
      else for (const [c, tint] of [142, 228, 255].entries()) {
        data[offset + c] = Math.round((4 * data[offset + c] + tint) / 5);
      }
    } else if (phase === 'invite') {
      for (const [u, v] of [[-5.75, 0], [0, -1.3], [5.75, 0]]) {
        const d = Math.hypot(x - u, y - v);
        if (d < 2.8) data.writeUInt32BE(d > 1.8 ? dark : v ? light : gold, offset);
      }
    } else {
      if (r > 6.7 && r < 9.3) data.writeUInt32BE(Math.abs(r - 8) < 0.7 ? light : dark, offset);
      for (const [i, u] of [-4.5, 0, 4.5].entries()) {
        const d = Math.hypot(x - u, y);
        if (d >= 2.2) continue;
        const on = phase === 'two' && filled.includes(i);
        data.writeUInt32BE(d > 1.6 ? dark : on ? gold : d < 0.9 ? dark : light, offset);
      }
    }
  }
  return image;
}

export function companionPictures(side = 104, doubled = false) {
  const pictures = new Map();
  for (const [role, poses] of [['star', [94, 95, 98, 100]], ['qingya', [6, 7, 6, 6]]]) {
    for (const [index, phase] of ['bubble', 'invite', 'listen', 'two'].entries()) {
      for (const left of [false, true]) {
        const image = body(role, poses[index], left, side, doubled);
        const name = [role, phase, left ? 'left' : 'right'].join('-') + '.png';
        pictures.set(name, encode(draw(image, phase, left)));
      }
    }
  }
  return pictures;
}
