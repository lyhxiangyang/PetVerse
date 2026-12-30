// Independent physical indices, ordinary beats only. No host is launched.
import { encode } from '../../assets/tools/png.mjs';
import { raster, sourceCell } from './cell-fixtures.mjs';

export const bubble = {
  api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  menu: true, hold: true, fixed: true, wind: true, wheel: true, pop: true, timing: true,
  stale: true, interrupt: true, focus: true, reduced: true, mirror: true, privacy: true, exclusive: true,
};

// name, correct physical tile, similar or adjacent wrong pose
export const beats = [
  ['star-lift-1.png', 255, 238], ['star-lift-2.png', 59, 55],
  ['star-pop-1.png', 198, 200], ['star-pop-2.png', 197, 196],
  ['qingya-lift-1.png', 214, 219], ['qingya-lift-2.png', 215, 187],
  ['qingya-pop-1.png', 217, 219], ['qingya-pop-2.png', 218, 219],
];

export function bubblePictures(side = 104) {
  return new Map(beats.map(([name, index]) => [name, encode(raster(sourceCell(name, index), side))]));
}
