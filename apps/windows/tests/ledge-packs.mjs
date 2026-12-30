// Isolated variants of the fictional grid. In the two pixel failures the
// frame IDs and file digests are valid. Only the decoded artwork is wrong.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, decode, encode, tile } from '../../../assets/tools/png.mjs';

const [input, output] = process.argv.slice(2);
const grid = JSON.parse(readFileSync(join(input, 'manifest.json')));
const original = readFileSync(join(input, 'atlas.png'));
const portrait = readFileSync(join(input, 'portrait.png'));
const sizes = { 'ledge.fish': 900, 'ledge.hide': 460, 'cross.ready': 420, 'cross.air': 400,
                'cross.land': 350, 'cross.point': 480 };
const group = ['cross.ready', 'cross.air', 'cross.land'];
for (const [name, events] of [
  ['fish', ['ledge.fish']], ['jump', group], ['point', [...group, 'cross.point']],
  ['partial', group.slice(0, 2)], ['orphan', ['cross.point']], ['hide', ['ledge.hide']],
  ['alias', ['ledge.fish']], ['wrong', ['ledge.fish']],
  ['duplicate', ['ledge.fish']], ['mirror', ['ledge.fish']],
]) {
  const dir = join(output, name);
  mkdirSync(dir, { recursive: true });
  const pack = structuredClone(grid);
  for (const id of events) {
    pack.actions.push({ id, frames: name === 'alias' ? [1, 1] : [1, 3],
                        ms: [100, sizes[id] - 100], reduced: 1 });
    pack.events[id] = name === 'wrong' ? 'blink' : id;
  }
  let png = original;
  if (name === 'duplicate' || name === 'mirror') {
    const atlas = decode(png);
    const n = pack.cell;
    const first = tile(atlas, 1, n);
    // Make the mirror case unambiguously asymmetric even on a flat grid.
    for (let y = 40; y < 70; ++y) for (let x = 16; x < 38; ++x)
      first.data.writeUInt32BE(0x5b337aff, (y * n + x) * 4);
    copy(atlas, first, n, 0);
    if (name === 'mirror') {
      const second = tile(atlas, 1, n);
      for (let x = 0; x < n; ++x) copy(second, first, n - 1 - x, 0, x, 0, 1, n);
      assert.ok(!second.data.equals(first.data));
      copy(atlas, second, 0, n);
    } else copy(atlas, first, 0, n);
    png = encode(atlas);
    pack.sha256['atlas.png'] = createHash('sha256').update(png).digest('hex');
  }
  writeFileSync(join(dir, 'manifest.json'), JSON.stringify(pack));
  writeFileSync(join(dir, 'atlas.png'), png);
  writeFileSync(join(dir, 'portrait.png'), portrait);
}
