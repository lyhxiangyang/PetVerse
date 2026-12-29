// Shared reference data for the two native --self-test-pack consumers.
// The expected actions, speech and sample clock are independent of the host.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { isDeepStrictEqual } from 'node:util';

export const read = file => JSON.parse(readFileSync(file, 'utf8'));
export const speech = () => read(join(import.meta.dirname, '../libs/pet-core/src/speech/zh-CN.json'));
export const samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];
export const starId = 'fb6c7cf4-b606-4283-8bf0-b0661dcdba05';

function keys(object, names) {
  const allowed = names.split(' ');
  for (const key of Object.keys(object)) assert.ok(allowed.includes(key), 'unexpected pack field ' + key);
}

export function fields(actual, expected, prefix = '') {
  for (const [key, value] of Object.entries(expected)) {
    // A failed native report must not echo arbitrary text into the test log.
    assert.ok(isDeepStrictEqual(actual?.[key], value), prefix + key);
  }
}

export function checkPreview(report, m, prefix = '') {
  const framework = speech(), greet = framework.replies.greet[0];
  for (const value of [framework.welcome, greet.text]) {
    assert.ok(typeof value === 'string' && value.trim() && !/[{}]/.test(value), 'framework greeting');
  }
  assert.deepEqual([framework.welcomeBubble, greet.bubble], ['cloud', 'cloud']);
  fields(report, {
    passed: true, id: m.packId, default_name: m.defaultName, cell: m.cell, columns: m.columns,
    rows: m.rows, baseline: m.baseline, samples_ms: samples, alpha_hit: true, corner_passthrough: true,
    welcome_bubble: 1, greet_bubble: 1, welcome_text: framework.welcome, greet_reply: greet.text,
    proactive_available: false, proactive_options: 0, proactive_wake: 0,
  }, prefix);
  assert.ok(Number.isSafeInteger(report.examples_drawn) && report.examples_drawn > 0, prefix + 'examples_drawn');
  assert.ok(Number.isFinite(report.ledge_error_pt) && report.ledge_error_pt >= 0 && report.ledge_error_pt <= 1e-6,
    prefix + 'ledge_error_pt');
}

// These exact sequences belong only to the two shipped packs. External
// previews may omit ride/swing, use defaults or have no echo capability.
export function checkBuiltinPlay(m) {
  const star = m.packId === starId;
  fields(m, star ? {
    schema: 5, version: '0.10.0', columns: 11, rows: 20,
  } : {
    schema: 5, packId: '75e07656-3743-44e9-9d76-f0a1153be1d3', version: '1.1.0', columns: 12, rows: 12,
  });
  const start = star ? 32 : 33;
  const quiet = star ? 225 : 134;
  const rest = star ? 0 : 1;
  const beats = [
    ...(star ? [] : [
      ['drag.catch', [13, 10, 11], [60, 60, 60], 11],
      ['drag.wait', [14, 13, 11], [60, 60, 60], 11],
    ]),
    ['land.place_ledge', star ? [213, 214, 0] : [100, 3, 1], [70, 55, 58], star ? 46 : 6],
    ['land.catch_ledge', star ? [219, 42, 45] : [127, 72], star ? [70, 55, 58] : [88, 95], star ? 46 : 6],
    ['ride.left', star ? [215, 216] : [123, 124], [75, 105], rest],
    ['ride.right', star ? [215, 216] : [123, 124], [75, 105], rest],
    ['ride.up', star ? [42, 43] : [3, 4], [75, 105], rest],
    ['ride.down', star ? [217, 45, 217] : [125, 101, 125], [115, 70, 105], rest],
    ['ride.stop', star ? [218, 44, 0] : [126, 101, 1], [90, 70, 80], rest],
    ['drag.swing', star ? [220, 25, 221, 25] : [128, 129, 130, 129], [145, 75, 155, 85], star ? 25 : 11],
    ...['echo.first', 'echo.second', 'echo.third'].map((id, i) =>
      [id, [quiet - 3 + i, quiet], [85, 75], star ? 95 : 1]),
  ];
  assert.equal(m.actions.length, start + beats.length, 'built-in action count');
  for (const [i, [id, frames, ms, reduced]] of beats.entries()) {
    assert.equal(m.events[id], id, id + ' direct binding');
    fields(m.actions[start + i], {
      id, frames, ms, reduced, loop: star ? false : undefined, mirror: undefined, zones: undefined,
    }, id + '.');
  }
}

// These are assertions about the trusted fixtures, not another pack loader.
// Keep optional presentation bindings separate from any implementation fallback.
export function bindings(m) {
  assert.equal(m.schema, 5, 'pack schema');
  assert.match(m.packId, /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/);
  keys(m, 'schema packId version displayName defaultName cell columns rows baseline facing hit sha256 ' +
    'cellMap transitions actions zones events defaults reactions manual');
  const clips = new Map(m.actions.map(a => [a.id, a]));
  assert.equal(clips.size, m.actions.length, 'duplicate clip');
  const clip = id => {
    assert.ok(clips.has(id), 'unknown clip ' + id);
    return clips.get(id);
  };
  for (const action of m.actions) {
    keys(action, 'id frames fps ms loop reduced mirror zones pose autoJoin manualJoin gait stepFrames acceptWindowMs');
  }
  for (const zone of Object.values(m.zones ?? {}).flat()) keys(zone, 'part rect closed');
  for (const reaction of Object.values(m.reactions ?? {})) {
    keys(reaction, 'clip fx');
    clip(reaction.clip);
  }
  const resolve = entry => typeof entry === 'string' ? clip(entry) : clip(m.reactions?.[entry.reaction]?.clip);
  for (const entry of Object.values(m.events)) {
    if (typeof entry !== 'string') keys(entry, 'reaction');
    resolve(entry);
  }
  for (const id of Object.values(m.defaults ?? {})) clip(id);
  const has = key => Object.hasOwn(m.events, key) || Object.hasOwn(m.defaults ?? {}, key);
  const event = key => resolve(m.events[key] ?? m.defaults?.[key]);
  const manual = (m.manual ?? []).map(item => {
    keys(item, 'name clip reaction');
    assert.notEqual('clip' in item, 'reaction' in item);
    return resolve(item.clip ?? item);
  });
  assert.equal(has('invite.offer'), has('invite.hit'), 'paired invitation');
  const echo = ['echo.first', 'echo.second', 'echo.third'].filter(has);
  assert.ok(echo.length === 0 || echo.length === 3, 'incomplete echo bindings');
  if (has('invite.offer')) manual.unshift(event('invite.offer'));
  const autonomy = ['look', 'play', 'rest', 'hop', 'tidy', 'stretch', 'roll', 'wave', 'surprise']
    .map(name => 'idle.' + name).filter(has).map(event);
  return { event, manual, autonomy };
}
