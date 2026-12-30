// Validate the files actually written by the hidden native application.
import assert from 'node:assert/strict';
import { lstatSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { checkBlow } from './blow-report.mjs';
import { checkCompanion } from './companion-report.mjs';
import { checkChainImages, checkChainReport } from './chain-report.mjs';
import { decode } from '../../../assets/tools/png.mjs';

const root = process.argv[2];
const bytes = readFileSync(join(root, 'report.json'));
assert.ok(bytes.equals(readFileSync(join(root, 'results.json'))), 'different native reports');
const report = JSON.parse(bytes);
assert.deepEqual(report.play, {
  api: 1, events: 98, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  ride: true, brake: true, catch: true, place: true, swing: true, release: true,
  echo: true, keyboard: true, cancel: true, reduced: true, stale: true,
});

const folder = join(root, 'play');
const names = ['qingya-input.png', 'qingya-replay.png', 'star-input.png', 'star-replay.png'];
assert.ok(lstatSync(folder).isDirectory());
const entries = readdirSync(folder);
if (entries.includes('extra')) assert.ok(lstatSync(join(folder, 'extra')).isDirectory());
assert.deepEqual(entries.filter(n => n !== 'extra').sort(), names);
const frames = [];
for (const name of names) {
  const file = join(folder, name);
  const stat = lstatSync(file);
  assert.ok(stat.isFile() && stat.size >= 512 && stat.size <= 8 * 1024 * 1024, name);
  const { data, width, height } = decode(readFileSync(file), false, (w, h) => {
    assert.ok(w >= 210 && w <= 1280 && h >= 104 && h <= 1024, name);
  });
  let ink = 0, dark = 0;
  const colors = new Set();
  for (let p = 0; p < data.length; p += 4) {
    if (data[p + 3] < 200) continue;
    ++ink;
    if (data[p + 1] < 140) ++dark;
    colors.add(data.readUInt32BE(p));
  }
  assert.ok(ink > width * height / 2 && dark > 150 && colors.size > 100, name);
  for (const prior of frames) {
    assert.equal(prior.length, data.length);
    let changed = 0;
    for (let p = 0; p < data.length; p += 4) {
      if (data[p + 3] > 200 && prior[p + 3] > 200 &&
          Math.abs(data[p] - prior[p]) + Math.abs(data[p + 1] - prior[p + 1]) +
          Math.abs(data[p + 2] - prior[p + 2]) > 35) ++changed;
    }
    assert.ok(changed > width * height / 100, 'indistinguishable play image ' + name);
  }
  frames.push(data);
}
console.log('PASS  Windows play report and four distinct native controls');

assert.deepEqual(report.roam, {
  api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  flight: true, hop: true, stay: true, depart: true, fallback: true,
  stale: true, blocked: true, privacy: true, edges: true, answers: true,
});
function checkSprites(group, scenes) {
  const directory = join(root, group);
  const expected = ['qingya', 'star'].flatMap(pack => scenes.map(tag => pack + '-' + tag + '.png'));
  assert.ok(lstatSync(directory).isDirectory());
  assert.deepEqual(readdirSync(directory).sort(), expected.sort());
  const poses = [];
  for (const name of expected) {
    const path = join(directory, name);
    const stat = lstatSync(path);
    assert.ok(stat.isFile() && stat.size >= 512 && stat.size <= 8 * 1024 * 1024, name);
    const { data, width, height } = decode(readFileSync(path), false, (w, h) => {
      assert.ok(w === h && w >= 96 && w <= 2048, name);
    });
    const area = width * height;
    let clear = 0, ink = 0, soft = 0;
    const colors = new Set();
    for (let p = 0; p < data.length; p += 4) {
      if (!data[p + 3]) ++clear;
      else if (data[p + 3] !== 255) ++soft;
      else {
        ++ink;
        colors.add(data.readUInt32BE(p));
      }
    }
    assert.ok(clear > area / 10 && ink > area / 12 && soft > 15 && colors.size > 100, name);
    for (const prior of poses) assert.ok(!data.equals(prior), 'duplicate ' + group + ' pose ' + name);
    poses.push(data);
  }
}
checkSprites('roam', ['climb', 'hang', 'rest', 'rise']);
console.log('PASS  Windows roam report and eight distinct transparent sprites');

assert.deepEqual(report.ledge, {
  api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  fish: true, nap: true, nest: true, hide: true, reveal: true, balance: true, point: true,
  jump: true, catch: true, menu: true, stale: true, protected: true, quiet: true, privacy: true,
});
checkSprites('ledge', ['hide', 'reveal', 'balance', 'fish', 'nap', 'nest', 'point', 'ready', 'air', 'land']);
console.log('PASS  Windows ledge report and twenty distinct transparent sprites');

checkChainReport(report.chain, true);
checkChainImages(join(root, 'chain'), process.argv[3] ?? process.env.PV_EXCHANGE ??
  fileURLToPath(new URL('../../../assets', import.meta.url)), true);

checkBlow(root, report);
checkCompanion(root, report.companion, process.argv[3] ?? process.env.PV_EXCHANGE ??
  fileURLToPath(new URL('../../../assets', import.meta.url)));
