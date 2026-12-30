import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { bubbleStages } from './bubble-preview.mjs';

// Keep this list independent of child output. Only complete lines from
// PackStage.swift can contribute to the bounded diagnostic.
const stages = new Set(`
  application artwork activation policyRejected launch output
  engine panel start menu menuAction capture stop otherMenus
  menuReplay face zone reduced turned opposite
  chat contrast fontList fontMatch glyphs layout greeting reply accessibility
  passive adoption confirm wake ledge report cleanup returned
`.trim().split(/\s+/).map(name => `PV_PACK ${name}`));

const runs = new Set(['original', 'wave', 'minimal', 'variants', 'welcome', 'style', 'replies', 'proactive',
  'permissions', 'autonomy', 'reward', 'temperament', 'instance', 'hash', 'schema4', 'schema5', 'partialEcho',
  'shortSwing', 'partialFly', 'partialHop', 'badReady', 'finiteUp', 'loopingDown', 'longDown', 'badReference',
  'duplicateIdle', 'idleObject', 'hiddenMotion', 'partialHide', 'partialCross', 'hiddenLedge', 'reusedLedge',
  'aliasedLedge', 'lateCross', 'loopingAir', 'shortBeat', 'solo', 'bridge', 'sameArt', 'mirrorArt', 'qingya', 'rain',
  'leftChain', 'repeatOnly', 'oldChain', 'partialChain', 'openEdge', 'shadowed', 'defaultPart', 'ordinaryHole',
  'reducedHole', 'equalBeats', ...bubbleStages]);

export function checkPackExit(result, stage, out, started, expected = 0) {
  if (!result.error && !result.signal && result.status === expected) return;
  const marks = new Set();
  for (const line of (result.stderr ?? '').split(/\r?\n/)) {
    if (stages.has(line)) marks.add(line.slice('PV_PACK '.length));
  }
  const progress = ['.', 'menu.png', 'face.png', 'report.json']
    .map(name => existsSync(join(out, name)) ? '1' : '0').join('');
  // Raw spawn errors carry paths and arguments. stderr may include arbitrary
  // pack text and platform diagnostics, including on a timeout.
  const code = result.error?.code;
  const reason = ['ETIMEDOUT', 'ENOBUFS', 'ENOENT', 'EACCES'].includes(code)
    ? code : result.error ? 'spawnError' : 'exit';
  const signal = ['SIGTERM', 'SIGKILL', 'SIGABRT', 'SIGSEGV', 'SIGILL', 'SIGTRAP'].includes(result.signal)
    ? result.signal : '-';
  const status = Number.isInteger(result.status) ? result.status : '-';
  const elapsed = Math.round(performance.now() - started);
  const run = runs.has(stage) ? stage : 'unknown';
  assert.fail(`${run} --self-test-pack ${reason} ${elapsed}ms status=${status} signal=${signal} ` +
              `out/menu/face/report=${progress} stages=${[...marks].slice(-12).join('>') || '-'}`);
}
