import assert from 'node:assert/strict';
import { globSync, readFileSync } from 'node:fs';

const read = file => JSON.parse(readFileSync(file, 'utf8'));
const { schema, id, version, cell, columns, rows, actions, transitions, cellMap } = read('assets/starmoon/manifest.json');
assert.deepEqual([schema, id, version, cell, columns, rows], [2, 'H.starmoon', '0.5.0', 256, 8, 29]);
assert.ok(Array.isArray(actions) && actions.length === 26);
// 动作格与过渡格分开计数。即使总数一致，也不能移动动作之间的分界。
const starts = [0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95, 103,
  111, 119, 127, 135, 151, 163, 175, 187, 199, 211, 223];
for (const [i, action] of actions.entries()) {
  assert.deepEqual([action.code, action.start, action.count], [i + 1, starts[i], starts[i + 1] - starts[i]]);
}
const frames = starts.at(-1);
assert.deepEqual(transitions, [
  { id: 'settle', start: 223, count: 4, fps: 24 },
  { id: 'turn', start: 227, count: 4, fps: 24 },
  { id: 'stalk', start: 231, count: 4, fps: 24 },
  { id: 'miss', start: 235, count: 4, fps: 24 },
]);
const transitionTiles = transitions.flatMap(({ start, count }) =>
  Array.from({ length: count }, (_, i) => start + i));
const tiles = rows * columns;
// 同时核对逻辑格顺序和复用目标，不能仅看取值范围或去重后的格数。
const expected = Array.from({ length: tiles }, (_, i) => i);
expected.splice(46, 0, 0);
for (const tile of [150, 162, 174, 186, 198, 210]) expected.splice(tile, 0, 94);
assert.deepEqual(cellMap, expected);

function checkFrames(report, actionFrames) {
  assert.equal(actionFrames, frames);
  assert.equal(report.physical_tiles, tiles);
  assert.equal(report.transition_tiles, transitionTiles.length);
  assert.deepEqual(report.transition_seen, transitionTiles);
  for (const [field, min] of [['tease_far_dx_pt', 128], ['tease_run_dx_pt', 48]]) {
    assert.ok(Number.isFinite(report[field]) && report[field] >= min, field);
  }
  for (const [field, min] of [['tease_miss_floor', 4], ['tease_miss_ledge', 2]]) {
    assert.ok(Number.isSafeInteger(report[field]) && report[field] >= min, field);
  }
}

if (process.platform === 'win32') {
  const files = globSync('dist/windows-test/*/report.json');
  assert.equal(files.length, 1);
  const report = read(files[0]);
  assert.equal(report.passed, true);
  assert.equal(report.hidden, true);
  assert.equal(report.actions, actions.length);
  checkFrames(report, report.tiles);
  if ('chaseTiles' in report) assert.equal(report.chaseTiles, 16);
  assert.equal(report.reopens, 3);
} else {
  assert.equal(process.platform, 'darwin');
  const report = read('dist/mac-selftest/results.json');
  assert.equal(report.result, 'passed');
  assert.ok(Number.isInteger(report.assertions) && report.assertions > 0);
  assert.equal(report.profile_reopens, 3);
  assert.equal(report.visible_windows_at_exit, 0);
  checkFrames(report, report.atlas_frames);
  if ('chase_landing_dx_pt' in report) {
    // 两档各自按靠近、反向上挑、两拨一小扑、头顶的顺序记相对位移。
    const goals = [-61.6, -57.6, -14.4, 0, ...[61.6, -57.6, 14.4, 0].map(x => x * 104 / 96)];
    const landings = report.chase_landing_dx_pt;
    assert.ok(Array.isArray(landings) && landings.length === goals.length);
    goals.forEach((goal, i) => {
      assert.ok(Number.isFinite(landings[i]) && Math.abs(landings[i] - goal) < 0.01,
        `chase_landing_dx_pt[${i}]`);
    });
  }
  if ('actions' in report) assert.deepEqual(report.actions, actions.map(a => a.code));
}
