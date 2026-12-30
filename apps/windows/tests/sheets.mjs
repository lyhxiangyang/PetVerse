// Offline contact sheets, deliberately separate from the native roam/ proof.
// Two whole, different cells per action, ordered by the one-based action code.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, decode, encode, surface, tile } from '../../../assets/tools/png.mjs';

const [assets, output] = process.argv.slice(2);
mkdirSync(output, { recursive: true });
for (const [name, expected, excluded] of [['starmoon', 86, [207, 208, 209, 210]], ['qingya', 97, [96]]]) {
  const path = join(assets, name);
  const pack = JSON.parse(readFileSync(join(path, 'manifest.json'), 'utf8'));
  const { cell, columns, rows, actions, cellMap } = pack;
  assert.deepEqual([pack.schema, cell, actions.length], [7, 256, expected]);
  const rain = name === 'qingya';
  const order = ['look','play','rest','hop','tidy','stretch','roll','wave','surprise'];
  const idle = Object.keys(pack.events).filter(k => k.startsWith('idle.'));
  assert.deepEqual(idle.sort(), order.map(k => 'idle.' + k).sort());
  const indexOf = id => actions.findIndex(a => a.id === id) + 1;
  const slots = order.map(key => {
    const route = pack.events['idle.' + key];
    return Array.isArray(route) ? route.map(indexOf) : indexOf(route);
  });
  assert.deepEqual(slots, rain ? [11,[30,27],28,33,66,29,67,[8,32],68] : [9,10,11,19,22,23,24,25,26]);
  const offer = actions[indexOf(pack.events['invite.offer']) - 1];
  assert.deepEqual(offer.acceptWindowMs, rain ? [360,3360] : [417,3300]);
  if (rain) {
    for (const [number, id, first, duration, rate] of [[27,'canopy',76,2300,50], [32,'post',114,2480,24]]) {
      const clip = actions[number - 1];
      assert.deepEqual([clip.id, clip.frames[0], clip.ms.reduce((a,b) => a+b), clip.autoJoin],
                       [id, first, duration, {limit:4, fps:rate}]);
      assert.ok(clip.ms[0] - Math.ceil(4000 / rate) >= 17);
    }
  }
  console.log('PASS', name, 'idle actions', JSON.stringify(slots), 'invite', offer.acceptWindowMs);
  for (const type of ['fly', 'hop']) {
    const [ready, up, down] = ['ready', 'up', 'down'].map(phase => {
      const id = pack.events['roam.' + type + '.' + phase];
      assert.equal(typeof id, 'string');
      const clip = actions.find(a => a.id === id);
      assert.ok(clip && !clip.gait && !clip.stepFrames && !clip.accept);
      return clip;
    });
    const duration = clip => clip.ms.reduce((total, ms) => total + ms, 0);
    assert.equal(duration(ready), 620);
    assert.ok(!ready.loop && up.loop === true && !down.loop && duration(down) <= 2000);
    assert.deepEqual(down.ms.slice(0, 2), [40, 40]);
  }
  const atlas = readFileSync(join(path, 'atlas.png'));
  assert.equal(createHash('sha256').update(atlas).digest('hex'), pack.sha256['atlas.png']);
  const bounds = (w, h) => assert.ok(w <= 4096 && h <= 4096 && w * h <= 16777216);
  const image = decode(atlas, true, (w, h) => {
    bounds(w, h);
    assert.deepEqual([w, h], [columns * cell, rows * cell]);
  });
  const count = cellMap?.length ?? 220;
  const logical = new Set(actions.flatMap(a => [...a.frames, a.reduced].filter(Number.isInteger)));
  const indices = Array.from({length: count}, (_, i) => i);
  assert.deepEqual([...logical].sort((a, b) => a - b), indices.filter(i => !excluded.includes(i)));
  const physical = i => cellMap ? cellMap[i] : i;
  const used = new Set(indices.map(physical));
  assert.deepEqual([...used].sort((a, b) => a - b),
    Array.from({length: name === 'starmoon' ? 256 : 220}, (_, i) => i));

  const across = 7;
  const width = across * 2 * cell, height = Math.ceil(expected / across) * cell;
  bounds(width, height);
  const sheet = surface(width, height);
  for (const [index, action] of actions.entries()) {
    const first = tile(image, physical(action.frames[0]), cell);
    let next;
    for (const i of action.frames.slice(1)) {
      const pose = tile(image, physical(i), cell);
      if (!pose.data.equals(first.data)) {
        next = pose;
        break;
      }
    }
    assert.ok(next, name + ' ' + action.id + ' has no second distinct pose');
    const x = index % across * 2 * cell, y = Math.floor(index / across) * cell;
    copy(sheet, first, x, y);
    copy(sheet, next, x + cell, y);
  }
  const file = join(output, name + '.png');
  writeFileSync(file, encode(sheet));
  assert.ok(decode(readFileSync(file), true, bounds).data.equals(sheet.data));
  console.log('PASS', name, expected, 'actions,', logical.size, 'logical cells,', width, 'x', height);
}
