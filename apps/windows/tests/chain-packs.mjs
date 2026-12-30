// Fictional 128px grid. Supply the optional third directory only for the
// portable raw pixel transport. Native previews always load just three files.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, decode, encode, tile } from '../../../assets/tools/png.mjs';

const [input, output, pixels] = process.argv.slice(2);
const grid = JSON.parse(readFileSync(join(input, 'manifest.json')));
const original = readFileSync(join(input, 'atlas.png'));
const portrait = readFileSync(join(input, 'portrait.png'));
const hash = bytes => createHash('sha256').update(bytes).digest('hex');
assert.deepEqual([grid.schema, grid.cell, grid.columns, grid.rows], [6,128,3,2]);
assert.equal(grid.sha256['atlas.png'], hash(original));
const edge = 42.5 / 128;
const valid = ['left', 'repeat', 'none'];
const geometry = ['wrong', 'open', 'occluded', 'partial', 'old', 'fx-only'];
const artwork = ['ordinary', 'reduced', 'thin', 'off', 'edge', 'duplicate', 'mirror'];
if (pixels) mkdirSync(pixels, { recursive: true });
for (const name of [...valid, ...geometry, ...artwork]) {
  const pack = structuredClone(grid);
  pack.schema = name === 'old' ? 6 : 7;
  pack.facing = 'left';
  const atlas = decode(original);
  const n = pack.cell;
  if (name !== 'none') {
    pack.actions[0].reduced = 1;
    pack.zones.front.push(
      { part: 'tip', rect: [.26,.62,edge,.82], closed: [true,true,true,false] },
      { part: 'tip', rect: [.63,.60,.76,.8] });
    pack.events['touch.part.tip'] = { reaction: 'twinkle' };
    pack.reactions = { twinkle: { clip: 'blink', fx: 'spark' } };
    pack.chains = [];
    if (name !== 'repeat') {
      pack.chains.push({ from: 'face', to: 'tip', mark: 'ring', at: [edge,.72] });
      pack.events['chain.pair'] = 'end';
      pack.actions.push({ id: 'end', frames: [1,3,5], ms: [100,400,100], reduced: 5 });
    }
    pack.chains.push({ from: 'tip', to: 'tip', mark: 'star', at: [.68,.7] });
    pack.actions.push({ id: 'again', frames: [4,0,3], ms: [120,340,140], reduced: 3 });
    pack.events['chain.repeat'] = 'again';
  }
  const first = pack.chains?.[0];
  switch (name) {
    case 'left':
      // A fully transparent slot under the left arc of the ring, and soft
      // but genuinely hittable ink right at its centre on every base tile.
      for (let id = 0; id < 3; ++id) for (let y = 88; y <= 96; ++y)
        for (let x = 32; x <= 45; ++x) {
          const offset = (y * atlas.width + id * n + x) * 4;
          if (x <= 37 || x >= 40) atlas.data.writeUInt32BE(x <= 37 ? 0 : 0x4e945020, offset);
        }
      break;
    case 'wrong': first.at = [.43,.42]; break;
    case 'open': pack.zones.front[1].closed[2] = false; break;
    case 'occluded': pack.zones.front[0].rect[3] = .8; break;
    case 'partial': delete pack.events['chain.repeat']; break;
    case 'fx-only': delete pack.reactions.twinkle.clip; break;
    case 'thin': pack.zones.front[1].rect[0] = edge - .0001; break;
    case 'edge':
    case 'off': {
      const u = name === 'edge' ? .04 : .16;
      first.at = [u,.72];
      pack.zones.front[1].rect[0] = .01;
      if (name === 'edge') for (let id = 0; id < 3; ++id)
        for (let y = 86; y < 100; ++y) for (let x = 3; x < 25; ++x)
          atlas.data.writeUInt32BE(0x58a77cff, (y * atlas.width + id * n + x) * 4);
      break;
    }
    case 'ordinary':
    case 'reduced': {
      const id = name === 'reduced' ? 1 : 2;
      const pos = (Math.floor(.72 * n) * atlas.width + id * n + Math.floor(edge * n)) * 4;
      assert.equal(atlas.data[pos+3], 255);
      atlas.data.writeUInt32BE(name === 'reduced' ? 0x00ff0007 : 0, pos);
      break;
    }
    case 'mirror':
    case 'duplicate': {
      const source = tile(atlas, 1, n);
      source.data.writeUInt32BE(0x108a51ff, (40 * n + 30) * 4);
      copy(atlas, source, n, 0);
      if (name === 'mirror')
        for (let x = 0; x < n; ++x) copy(atlas, source, n - 1 - x, n, x, 0, 1, n);
      else copy(atlas, source, 0, n);
      break;
    }
  }
  const png = encode(atlas);
  pack.sha256['atlas.png'] = hash(png);
  const dir = join(output, name);
  mkdirSync(dir, { recursive: true });
  const json = JSON.stringify(pack).replaceAll('"tip"', '"t\\u0069p"');
  writeFileSync(join(dir, 'manifest.json'), json);
  writeFileSync(join(dir, 'atlas.png'), png);
  writeFileSync(join(dir, 'portrait.png'), portrait);
  if (pixels) {
    const { data } = decode(png);
    for (let i = 0; i < data.length; i += 4) {
      const a = data[i+3] / 255, red = data[i];
      data[i] = Math.round(data[i+2] * a);
      data[i+1] = Math.round(data[i+1] * a);
      data[i+2] = Math.round(red * a);
    }
    writeFileSync(join(pixels, name + '.bgra'), data);
  }
}
console.log('Generated left-facing closed-edge grid, repeat-only, no chain and',
            geometry.length + artwork.length, 'invalid variants');
