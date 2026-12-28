import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { checkPackExit } from '../pack-progress.mjs';

function failure(result, out, pattern) {
  assert.throws(() => checkPackExit(result, 'original', out, performance.now()), error => {
    assert.match(error.message, pattern);
    assert.doesNotMatch(error.stack, /PRIVATE|::warning|\x1b/);
    return true;
  });
}

test('timeouts retain only exact pack markers, exit facts and file presence', t => {
  const out = mkdtempSync(join(tmpdir(), 'PRIVATE-'));
  t.after(() => rmSync(out, { recursive: true, force: true }));
  writeFileSync(join(out, 'menu.png'), 'PRIVATE');
  const error = Object.assign(new Error('PRIVATE'), { code: 'ETIMEDOUT', spawnargs: [out] });
  const stderr = [
    'PV_PACK application', 'PV_PACK PRIVATE', 'PV_PACK menu\x1b[0m', 'PV_PACK menu PRIVATE',
    '::warning::PRIVATE', 'PV_PACK launch', 'PV_PACK launch', 'prefix PV_PACK glyphs', 'PV_PACK chat',
  ].join('\r\n');
  failure({ error, stderr, stdout: 'PRIVATE', status: null, signal: 'SIGTERM' }, out,
          /^original --self-test-pack ETIMEDOUT \d+ms status=- signal=SIGTERM out\/menu\/face\/report=1100 stages=application>launch>chat$/);
});

test('nonzero exits and unknown spawn errors never print raw output or arguments', () => {
  const out = join(tmpdir(), 'PRIVATE-not-created', 'missing');
  failure({ status: 1, stderr: 'PRIVATE', stdout: 'PRIVATE' }, out, /exit .*status=1 .*stages=-$/);
  failure({ error: { code: 'PRIVATE' }, status: 0, signal: 'PRIVATE' }, out, /spawnError .*signal=- /);
  checkPackExit({ status: 0, stderr: 'PRIVATE' }, 'wave', out, performance.now());
});

test('the parent accepts each Swift stage and limits the tail to twelve', () => {
  const swift = readFileSync(new URL('../../apps/macos/Sources/PackStage.swift', import.meta.url), 'utf8');
  const names = [...swift.matchAll(/^    case (.+)$/gm)].flatMap(match => match[1].split(', '));
  assert.ok(names.length > 12);
  const out = join(tmpdir(), 'PRIVATE-not-created', 'missing');
  for (const name of names) {
    failure({ status: 1, stderr: `PV_PACK ${name}\n` }, out, new RegExp(`stages=${name}$`));
  }
  const stderr = names.map(name => `PV_PACK ${name}`).join('\n');
  failure({ status: 1, stderr }, out, new RegExp(`stages=${names.slice(-12).join('>')}$`));
});
