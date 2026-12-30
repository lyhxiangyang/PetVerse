import { encode } from '../../assets/tools/png.mjs';
import { raster, sourceCell } from './cell-fixtures.mjs';

export const chain = {
  api: 1, events: 102, packs: ['starmoon', 'qingya'], sizes: [96, 104],
  pair: true, repeat: true, expiry: true, timing: true, interrupt: true, hover: true,
  rewards: true, reduced: true, mirror: true, hit: true, reunion: true, answers: true, privacy: true,
};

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
