// Synthetic crops for testing the report gate. Never use these as host evidence.
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { decode, encode, surface, tile } from '../../assets/tools/png.mjs';
import { bubblePictures } from './bubble-fixtures.mjs';
import { chainPictures } from './chain-fixtures.mjs';
import { companionPictures } from './companion-fixtures.mjs';
import { desktopPictures } from './desktop-fixtures.mjs';
import { managementPictures } from './management-fixtures.mjs';

export const roam = {
  api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  flight: true, hop: true, stay: true, depart: true, fallback: true,
  stale: true, blocked: true, privacy: true, edges: true, answers: true,
};

export const ledge = {
  api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  fish: true, nap: true, nest: true, hide: true, reveal: true, balance: true, point: true,
  jump: true, catch: true, menu: true, stale: true, protected: true, quiet: true, privacy: true,
};

// Fixed physical indices independent of both the validator and event bindings.
const phases = ['hide', 'reveal', 'balance', 'fish', 'nap', 'nest', 'point', 'ready', 'air', 'land'];
export const ledgeCells = {
  star: [228, 229, 231, 239, 243, 234, 245, 247, 249, 252],
  qingya: [177, 178, 180, 188, 192, 183, 194, 196, 198, 201],
};

export function scaleCell(cell, size, mirror = false) {
  const result = surface(size, size);
  const sample = i => Math.floor((i + 0.5) * cell.width / size);
  for (let y = 0; y < size; ++y) {
    for (let x = 0; x < size; ++x) {
      const src = (sample(y) * cell.width + sample(mirror ? size - 1 - x : x)) * 4;
      result.data.writeUInt32BE(cell.data.readUInt32BE(src), (y * size + x) * 4);
    }
  }
  return result;
}

export function sourceCells(group = 'roam') {
  const cells = new Map();
  for (const [prefix, pack, codes] of [
    ['star', 'starmoon', [66, 13, 14, 9]], ['qingya', 'qingya', [78, 48, 49, 11]],
  ]) {
    const dir = join(import.meta.dirname, '../../assets', pack);
    const m = JSON.parse(readFileSync(join(dir, 'manifest.json')));
    const atlas = decode(readFileSync(join(dir, 'atlas.png')));
    if (group === 'ledge') {
      for (const [i, phase] of phases.entries()) {
        cells.set(prefix + '-' + phase + '.png', tile(atlas, ledgeCells[prefix][i]));
      }
      continue;
    }
    for (const [index, phase] of ['rise', 'climb', 'hang', 'rest'].entries()) {
      const frame = m.actions[codes[index] - 1].frames[0];
      cells.set(prefix + '-' + phase + '.png', tile(atlas, m.cellMap?.[frame] ?? frame));
    }
  }
  return cells;
}

export function pictures(cells = sourceCells(), size = 96, mirror = false) {
  return new Map([...cells].map(([name, cell]) => [name, encode(scaleCell(cell, size, mirror))]));
}

if (import.meta.main ?? (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url)) {
  for (const [name, data] of pictures()) writeFileSync(join(process.argv[2], name), data, { flag: 'wx' });
  if (process.argv[3]) {
    for (const [name, data] of pictures(sourceCells('ledge'))) writeFileSync(join(process.argv[3], name), data, { flag: 'wx' });
  }
  if (process.argv[4]) {
    for (const [name, data] of chainPictures()) writeFileSync(join(process.argv[4], name), data, { flag: 'wx' });
  }
  if (process.argv[5]) {
    for (const [name, data] of bubblePictures()) writeFileSync(join(process.argv[5], name), data, { flag: 'wx' });
  }
  if (process.argv[6]) {
    for (const [name, data] of companionPictures()) writeFileSync(join(process.argv[6], name), data, { flag: 'wx' });
  }
  if (process.argv[7]) {
    for (const [name, data] of managementPictures()) writeFileSync(join(process.argv[7], name), data, { flag: 'wx' });
  }
  if (process.argv[8]) {
    for (const [name, data] of desktopPictures()) writeFileSync(join(process.argv[8], name), data, { flag: 'wx' });
  }
}
