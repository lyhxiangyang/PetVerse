import assert from 'node:assert/strict';
import { globSync, readFileSync } from 'node:fs';

const read = file => JSON.parse(readFileSync(file, 'utf8'));
const { actions } = read('assets/starmoon/manifest.json');
assert.ok(Array.isArray(actions) && actions.length > 0);
const frames = actions.reduce((sum, action) => sum + action.count, 0);

if (process.platform === 'win32') {
  const files = globSync('dist/windows-test/*/report.json');
  assert.equal(files.length, 1);
  const report = read(files[0]);
  assert.equal(report.passed, true);
  assert.equal(report.hidden, true);
  assert.equal(report.actions, actions.length);
  assert.equal(report.tiles, frames);
  assert.equal(report.reopens, 3);
} else {
  assert.equal(process.platform, 'darwin');
  const report = read('dist/mac-selftest/results.json');
  assert.equal(report.result, 'passed');
  assert.ok(Number.isInteger(report.assertions) && report.assertions > 0);
  assert.equal(report.profile_reopens, 3);
  assert.equal(report.visible_windows_at_exit, 0);
  assert.equal(report.atlas_frames, frames);
  // Older macOS reports include the frame count but no list of action codes.
  if ('actions' in report) {
    assert.deepEqual(report.actions, actions.map(a => a.code).sort((a, b) => a - b));
  }
}
