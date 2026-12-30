// Shared reference data for the two native --self-test-pack consumers.
// The expected actions, speech and sample clock are independent of the host.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { isDeepStrictEqual } from 'node:util';
import { chainKeys, checkChains } from './chain-rules.mjs';
export { chainKeys, hitPart } from './chain-rules.mjs';

export const read = file => JSON.parse(readFileSync(file, 'utf8'));
export const speech = () => read(join(import.meta.dirname, '../libs/pet-core/src/speech/zh-CN.json'));
export const samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];
export const starId = 'fb6c7cf4-b606-4283-8bf0-b0661dcdba05';
export const qingyaId = '75e07656-3743-44e9-9d76-f0a1153be1d3';
const idle = ['look', 'play', 'rest', 'hop', 'tidy', 'stretch', 'roll', 'wave', 'surprise']
  .map(name => 'idle.' + name);
const play = new Set(['idle.play', 'idle.hop', 'idle.roll', 'idle.wave']);
const roam = ['fly', 'hop'].map(kind => ['ready', 'up', 'down'].map(phase => 'roam.' + kind + '.' + phase));
// Offsets from the first new logical cell, beats and reduced pose. These
// expectations are independent of both the atlas builder and the engine.
const ledge = [
  ['ledge.hide', [0, 1, 2], [90, 130, 240], 2],
  ['ledge.reveal', [3, 0], [100, 280], 0],
  ['ledge.balance', [4, 5], [90, 270], 4],
  ['ledge.fish', [9, 10, 11, 12, 13, 14], [100, 200, 175, 190, 230, 335], 14],
  ['ledge.nap', [15, 16, 17], [100, 390, 650], 17],
  ['corner.nest', [6, 7, 8], [100, 340, 660], 8],
  ['cross.point', [18, 19], [100, 380], 19],
  ['cross.ready', [20, 21], [100, 320], 21],
  ['cross.air', [22, 23, 24], [100, 190, 130], 23],
  ['cross.land', [25, 26], [90, 260], 26],
];
export const ledgeKeys = ledge.map(([key]) => key);
export const bubbleKeys = ['bubble.lift', 'bubble.pop'];
const dedicated = [...ledgeKeys, ...chainKeys, ...bubbleKeys];
const directOnly = new Set(['pose.base', 'invite.offer', 'invite.hit', ...roam.flat(), ...dedicated]);
const motion = new Set(['pose.rest', 'pose.stand', 'travel.walk', 'travel.run', 'drag.hold', 'air.fall', 'air.rise',
  'air.glide', 'edge.peek', 'edge.climb', 'edge.hang', 'land', ...roam.flat()]);

function keys(object, names) {
  assert.ok(object && typeof object === 'object' && !Array.isArray(object), 'expected a pack object');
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
    schema: 7, version: '0.14.0', columns: 16, rows: 16,
  } : {
    schema: 7, packId: qingyaId, version: '1.6.0', columns: 14, rows: 16,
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
  assert.equal(m.actions.length, star ? 86 : 97, 'built-in action count');
  for (const [i, [id, frames, ms, reduced]] of beats.entries()) {
    assert.equal(m.events[id], id, id + ' direct binding');
    fields(m.actions[start + i], {
      id, frames, ms, reduced, loop: star ? false : undefined, mirror: undefined, zones: undefined,
    }, id + '.');
  }
  const additions = star ? [
    'air.rise', 'drag.unhook', 'drag.lift', 'place.side', 'place.top', 'throw.level', 'throw.down',
    'air.apex', 'air.ceiling', 'air.wall_up', 'air.wall_down', 'edge.hang_drop', 'land.entry', 'land.climb',
    'land.glide', 'land.throw', 'ledge.blocked', 'ledge.adjust', 'travel.turn', 'chat.open', 'invite.timeout',
  ] : [
    'edge.peek', 'edge.climb', 'edge.hang', 'reunion.calm', 'drag.unhook', 'place.side', 'place.top',
    'throw.up', 'throw.level', 'throw.down', 'air.ceiling', 'air.wall_up', 'air.wall_down', 'edge.hang_drop',
    'land.entry', 'land.climb', 'ledge.lost', 'travel.turn', 'chat.open', 'idle.tidy', 'idle.roll', 'idle.surprise',
    'answer.cozy', 'answer.breeze', 'answer.spark', 'answer.look', 'answer.tap', 'answer.gaze', 'answer.rest', 'answer.hop',
  ];
  for (const [i, id] of [...additions, ...roam.flat()].entries()) {
    assert.equal(m.events[id], id, id + ' direct binding');
    assert.equal(m.actions[start + beats.length + i].id, id, id + ' action order');
  }
  assert.deepEqual(m.defaults, {}, 'built-in defaults');
  assert.equal(Object.keys(m.events).length, 104, 'built-in direct event keys');
  fields(m, { facing: 'right', cell: 256, baseline: 250 });
  if (star) {
    assert.equal(m.cellMap.length, 262, 'logical cell count');
    const shared = new Map([[46, 0], ...[146, 158, 170, 182, 194].map(i => [i, 94])]);
    let physical = 0;
    assert.deepEqual(m.cellMap, Array.from({ length: 262 }, (_, i) => shared.get(i) ?? physical++), 'cell map');
  } else assert.equal(m.cellMap, undefined, 'qingya physical cells');
  const first = star ? 232 : 175;
  for (const [i, [id, offsets, ms, reduced]] of ledge.entries()) {
    assert.equal(m.events[id], id, id + ' direct binding');
    assert.deepEqual(m.actions[(star ? 70 : 82) + i],
      { id, frames: offsets.map(n => first + n), ms, reduced: first + reduced }, id + ' beats');
  }
  checkBuiltinChains(m, star);
  checkBuiltinBubbles(m, star);
  const { event, variants } = bindings(m);
  checkBuiltinIdle(m, star, variants);
  assert.deepEqual(event('throw.up').ms, [32, 32], 'throw.up');
  assert.equal(event('air.rise').ms[0], 120, 'air.rise');
  for (const key of ['throw.level', 'throw.down', 'edge.hang_drop', 'ledge.lost', 'ledge.blocked', 'travel.turn']) {
    assert.deepEqual(event(key).ms, [40, 40], key);
  }
  const phases = star ? [
    [[211, 212, 213, 214, 0, 42, 43, 217], [40, 40, 40, 40, 110, 115, 150, 85], 0],
    [[226, 227, 228], [105, 75, 125], 226],
    [[36, 229], [40, 40], 229],
    [[211, 212, 213, 214, 0, 42, 43, 44], [40, 40, 40, 40, 110, 100, 170, 80], 0],
    [[226, 228], [110, 155], 228],
    [[229, 32], [40, 40], 229],
  ] : [
    [[8, 76, 75, 74, 73, 72, 71, 70, 135], [160, 60, 50, 50, 50, 50, 50, 50, 100], 8],
    [[136, 23, 22], [160, 135, 180], 136],
    [[26, 21], [40, 40], 21],
    [[8, 5, 27, 28], [200, 100, 210, 110], 8],
    [[10, 13], [105, 155], 13],
    [[14, 11], [40, 40], 11],
  ];
  for (const [i, key] of roam.flat().entries()) {
    const [frames, ms, reduced] = phases[i];
    fields(event(key), { frames, ms, reduced, mirror: undefined, zones: undefined }, key + '.');
  }
}

// Only the official rain pack uses arrays. Compare the complete clips in
// *binding* order, including the original manual joins and reduced cels.
function checkBuiltinIdle(m, star, variants) {
  const arrays = Object.keys(m.events).filter(key => Array.isArray(m.events[key])).sort();
  assert.deepEqual(arrays, star ? [] : ['idle.play', 'idle.wave'], 'built-in idle arrays');
  if (star) {
    assert.equal(m.events['idle.play'], 'h.starplay', 'idle.play star binding');
    assert.equal(m.events['idle.wave'], 'h.flutter', 'idle.wave star binding');
    assert.deepEqual(variants('idle.play'), [{
      id: 'h.starplay', frames: [55, 56, 57, 58, 59, 60, 61, 62], fps: 8, loop: false,
      reduced: 55, pose: 'low', autoJoin: { limit: 4, fps: 48 },
    }], 'h.starplay beats and joins');
    assert.deepEqual(variants('idle.wave'), [{
      id: 'h.flutter', frames: [183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194],
      fps: 12, loop: false, reduced: 189, pose: 'front', autoJoin: { limit: 1, fps: 24 },
    }], 'h.flutter beats and joins');
    return;
  }
  assert.equal(m.sha256['atlas.png'], 'c9a6aa92817a5e529512a1932743e553225f2872f44265ae5db66edf837a2837',
    'qingya original atlas');
  assert.deepEqual(m.reactions, {}, 'qingya reactions');
  assert.deepEqual(m.manual, [
    { name: '撑伞', clip: 'canopy' }, { name: '伞下听雨', clip: 'rain' }, { name: '寄晴信', clip: 'post' },
    { name: '嫩芽接雨', clip: 'raindrop' }, { name: '伸懒腰', clip: 'stretch' }, { name: '踩水花', clip: 'stomp' },
  ], 'qingya manual action codes and labels');
  assert.deepEqual(m.transitions, {
    path: [33, 34, 35, 7, 5, 4, 3, 0, 96, 97, 98, 76, 75, 74, 73],
    poses: { wet: 0, front: 4, standing: 8, side: 11, folding: 15 },
    boundary: [{ pose: 'front', toward: 'folding', at: 11 }],
    cuts: [
      { from: 'front', to: 'side', limit: 2, indices: [5, 9] },
      { from: 'standing', to: 'side', limit: 2, indices: [9, 10] },
      { from: 'front', to: 'side', limit: 4, indices: [4, 5, 8, 9] },
    ],
    turnIndices: [10, 9, 8],
  }, 'qingya transitions');
  const join = { limit: 4, fps: 24 };
  const expected = {
    'idle.play': [
      { id: 'raindrop', frames: [36, 37, 38, 39, 40, 41, 42, 43, 44],
        ms: [240, 240, 160, 150, 200, 110, 100, 240, 280], reduced: 37, pose: 'front', autoJoin: join, manualJoin: join },
      { id: 'canopy', frames: [76, 75, 74, 73, 72, 71, 70, 71, 72, 73, 74, 75, 76, 77],
        ms: [100, 125, 100, 110, 80, 90, 850, 85, 85, 110, 110, 125, 150, 180],
        reduced: 70, pose: 'front', autoJoin: { limit: 4, fps: 48 } },
    ],
    'idle.wave': [
      { id: 'wave', frames: [78, 79, 80, 79, 80, 79, 6],
        ms: [175, 150, 190, 150, 155, 110, 70], reduced: 80, pose: 'front' },
      { id: 'post', frames: [114, 115, 116, 117, 118, 119, 120, 121, 122],
        ms: [230, 220, 340, 360, 250, 320, 190, 205, 365], reduced: 116, pose: 'front', autoJoin: join, manualJoin: join },
    ],
  };
  for (const [key, clips] of Object.entries(expected)) {
    assert.deepEqual(m.events[key], clips.map(a => a.id), key + ' direct variants');
    const actual = variants(key);
    for (const [i, clip] of clips.entries()) {
      assert.deepEqual(actual[i], clip, key + ' ' + clip.id + ' beats and joins');
    }
  }
}

function checkBuiltinBubbles(m, star) {
  const beats = star ? [
    [[261, 60, 59, 224, 95], [460, 160, 235, 285, 110], 261],
    [[204, 203, 195, 95], [190, 160, 510, 140], 195],
  ] : [
    [[214, 215, 216, 6], [200, 285, 520, 125], 216],
    [[217, 218, 219, 6], [210, 380, 385, 125], 218],
  ];
  for (const [i, id] of bubbleKeys.entries()) {
    const [frames, ms, reduced] = beats[i];
    assert.equal(m.events[id], id, id + ' direct binding');
    assert.deepEqual(m.actions[(star ? 84 : 95) + i], { id, frames, ms, reduced }, id + ' beats');
  }
}

function checkBuiltinChains(m, star) {
  assert.deepEqual(m.chains, star ? [
    { from: 'wing', to: 'paw', mark: 'feather', at: [95 / 256, 223 / 256] },
    { from: 'paw', to: 'paw', mark: 'star', at: [95 / 256, 223 / 256] },
  ] : [
    { from: 'umbrella', to: 'sprout', mark: 'drop', at: [128.5 / 256, 80.5 / 256] },
    { from: 'boots', to: 'boots', mark: 'ripple', at: [127.5 / 256, 227.5 / 256] },
  ], 'chain rules');
  assert.deepEqual(Object.keys(m.events).slice(-4), [...chainKeys, ...bubbleKeys], 'chain and bubble event order');
  const beats = star ? [
    [81, 'chain.pair', [113, 259, 100, 95], [160, 650, 200, 110], 259],
    [82, 'chain.repeat', [150, 260, 152, 136, 95], [120, 520, 160, 220, 100], 260],
    [83, 'reunion.calm', [136, 100, 136, 160, 162, 164, 167, 169, 95],
      [140, 340, 130, 130, 100, 230, 180, 130, 120], 100],
    [84, 'reunion.play', [137, 139, 138, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194],
      [100, 165, 85, 55, 55, 60, 55, 55, 55, 55, 55, 55, 65, 85], 139],
  ] : [
    [93, 'chain.pair', [202, 203, 204, 7, 6], [175, 215, 530, 140, 110], 204],
    [94, 'chain.repeat', [205, 206, 207, 4, 5, 6], [170, 390, 275, 90, 90, 115], 206],
    [95, 'reunion.play', [78, 209, 79, 80, 79, 6], [145, 310, 140, 185, 125, 95], 209],
    [50, 'reunion.calm', [78, 47, 208, 47, 6], [170, 220, 520, 250, 140], 208],
    [69, 'answer.cozy', [81, 139, 210, 139, 6], [190, 310, 570, 215, 170], 210],
    [72, 'answer.look', [140, 211, 212, 211, 102, 6], [200, 325, 380, 135, 130, 110], 212],
    [73, 'answer.tap', [4, 3, 213, 3, 213, 4, 5, 6], [95, 125, 260, 115, 270, 95, 90, 105], 213],
  ];
  for (const [code, id, frames, ms, reduced] of beats) {
    assert.equal(m.events[id], id, id + ' direct binding');
    assert.deepEqual(m.actions[code - 1], { id, frames, ms, reduced }, id + ' beats');
  }
  if (!star) {
    assert.equal(m.events['answer.stretch'], 'stretch');
    fields(m.actions[28], { id: 'stretch', frames: [52, 48, 53, 47, 6],
      ms: [300, 210, 640, 260, 150], reduced: 53 }, 'answer.stretch ');
  }
}

export function duration(action) {
  const { frames, fps, ms, id } = action;
  assert.ok(Array.isArray(frames) && frames.length > 0, id + ' frames');
  if (ms === undefined) {
    assert.ok(Number.isInteger(fps) && fps >= 1 && fps <= 120, id + ' fps');
    return Math.ceil(frames.length * 1000 / fps);
  }
  assert.ok(fps === undefined && Array.isArray(ms) && ms.length === frames.length &&
    ms.every(t => Number.isInteger(t) && t > 0), id + ' ms');
  return ms.reduce((sum, t) => sum + t, 0);
}

function checkOptions(action, looping, key) {
  assert.equal(action.loop === undefined ? false : action.loop, looping, key + ' loop');
  for (const option of ['gait', 'stepFrames', 'acceptWindowMs']) assert.ok(!(option in action), key + ' ' + option);
}

function checkRoam(events, clip) {
  for (const group of roam) {
    if (!group.some(key => Object.hasOwn(events, key))) continue;
    for (const [phase, key] of group.entries()) {
      assert.equal(typeof events[key], 'string', key + ' requires direct binding');
      const action = clip(events[key]);
      checkOptions(action, phase === 1, key);
      assert.ok(!('autoJoin' in action), key + ' autoJoin');
      const total = duration(action);
      assert.ok(phase === 0 ? total === 620 : total <= (phase === 1 ? 60000 : 2000), key + ' duration');
    }
  }
}

// Authors can add a single stationary scene without the roam or cross
// families. Only direct bindings confer a capability, never the clip name.
function checkLedge(m) {
  for (const key of [...Object.keys(m.events), ...Object.keys(m.defaults ?? {})]) {
    if (/^(ledge|corner|cross)\./.test(key)) {
      assert.ok(ledgeKeys.includes(key) || ['ledge.lost', 'ledge.blocked', 'ledge.adjust'].includes(key), key);
    }
  }
  const has = key => Object.hasOwn(m.events, key);
  assert.equal(has('ledge.hide'), has('ledge.reveal'), 'incomplete hide/reveal');
  const cross = ['cross.ready', 'cross.air', 'cross.land'];
  if (has('cross.point') || cross.some(has)) assert.ok(cross.every(has), 'incomplete cross');
}

function physicalCells(m, action) {
  const cell = i => {
    const p = m.cellMap === undefined ? i : m.cellMap[i];
    assert.ok(Number.isInteger(i) && i >= 0 && Number.isInteger(p) && p >= 0 && p < m.columns * m.rows,
      action.id + ' invalid ledge, chain or bubble cell');
    return p;
  };
  if (action.reduced !== undefined) cell(action.reduced);
  return action.frames.map(cell);
}

function checkIndependentClips(m, clip) {
  for (const key of [...Object.keys(m.events), ...Object.keys(m.defaults ?? {})]) {
    if (key.startsWith('bubble.')) assert.ok(m.schema === 7 && bubbleKeys.includes(key), 'invalid ' + key);
  }
  const bubbles = bubbleKeys.filter(key => Object.hasOwn(m.events, key));
  assert.ok(bubbles.length === 0 || bubbles.length === 2, 'incomplete bubble group');
  for (const key of dedicated.filter(key => Object.hasOwn(m.events, key))) {
    const id = m.events[key];
    assert.equal(typeof id, 'string', key + ' requires direct binding');
    assert.ok(!Object.values(m.reactions ?? {}).some(r => r.clip === id), key + ' reaction');
    const action = clip(id);
    checkOptions(action, false, key);
    for (const option of ['zones', 'pose', 'autoJoin', 'manualJoin']) {
      assert.ok(!(option in action), key + ' ' + option);
    }
    assert.ok(action.mirror === undefined || action.mirror === 'follow', key + ' mirror');
    const total = duration(action);
    const chain = chainKeys.includes(key), bubble = bubbleKeys.includes(key);
    const [min, max] = bubble ? [300, 1800] : chain ? [550, 1800] :
      ['ledge.fish', 'ledge.nap', 'corner.nest'].includes(key) ? [800, 1400] :
      key === 'cross.ready' ? [420, 420] : key === 'cross.land' ? [350, 350] :
      key === 'cross.air' ? [300, 450] : [300, 600];
    assert.ok(total >= min && total <= max, key + ' duration');
    const cells = physicalCells(m, action);
    assert.ok(cells.length >= 2 && cells[0] !== cells[1], key + ' first two cells');
    const first = action.ms?.[0] ?? Math.ceil(1000 / action.fps);
    const second = action.ms?.[1] ?? Math.ceil(2000 / action.fps) - first;
    const [minFirst, maxFirst, minSecond] = bubble ? [80, 1800, 80] : chain ? [60, 180, 80] : [40, 100, 40];
    assert.ok(first >= minFirst && first <= maxFirst && second >= minSecond, key + ' first two beats');
  }
}

function role(key) {
  if (motion.has(key) || key.startsWith('land.')) return 'motion';
  return directOnly.has(key) ? key : 'show';
}

// These are assertions about the trusted fixtures, not another pack loader.
// Keep optional presentation bindings separate from any implementation fallback.
export function bindings(m) {
  assert.ok(m.schema === 6 || m.schema === 7, 'pack schema');
  assert.ok(m.facing === undefined || ['left', 'right'].includes(m.facing), 'pack facing');
  assert.ok(m.hit === undefined || m.hit === 'alpha', 'pack hit');
  assert.match(m.packId, /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/);
  keys(m, 'schema packId version displayName defaultName cell columns rows baseline facing hit sha256 ' +
    'cellMap transitions actions zones events defaults reactions manual' + (m.schema === 7 ? ' chains' : ''));
  const clips = new Map(m.actions.map(a => [a.id, a]));
  assert.equal(clips.size, m.actions.length, 'duplicate clip');
  const clip = id => {
    assert.ok(clips.has(id), 'unknown clip ' + id);
    return clips.get(id);
  };
  for (const action of m.actions) {
    keys(action, 'id frames fps ms loop reduced mirror zones pose autoJoin manualJoin gait stepFrames acceptWindowMs');
  }
  for (const zone of Object.values(m.zones ?? {}).flat()) {
    keys(zone, 'part rect closed');
    const { rect, closed, part } = zone;
    assert.match(part, /^[a-z][a-z0-9_-]{0,47}$/);
    assert.ok(Array.isArray(rect) && rect.length === 4 && rect.every(n => Number.isFinite(n) && n >= 0 && n <= 1) &&
      rect[0] < rect[2] && rect[1] < rect[3], 'zone rect');
    if (closed !== undefined) assert.ok(Array.isArray(closed) && closed.length === 4 &&
      closed.every(flag => typeof flag === 'boolean'), 'zone closed');
  }
  const roles = new Map();
  for (const reaction of Object.values(m.reactions ?? {})) {
    keys(reaction, 'clip fx');
    assert.equal(typeof reaction.clip, 'string', 'reaction clip');
    const action = clip(reaction.clip);
    if (reaction.fx !== undefined && reaction.fx !== 'none') {
      assert.ok(['heart', 'spark'].includes(reaction.fx), 'unknown reaction effect');
      // A declared touch effect reserves a show clip even if currently unused.
      checkOptions(action, false, reaction.clip);
      roles.set(action, 'show');
    }
  }
  const resolve = entry => typeof entry === 'string' ? clip(entry) : clip(m.reactions?.[entry.reaction]?.clip);
  const choices = new Map();
  function assign(key, actions) {
    const use = role(key);
    for (const action of actions) {
      assert.ok(!roles.has(action) || roles.get(action) === use, key + ' incompatible clip reuse');
      roles.set(action, use);
      if (m.chains && (key === 'pose.base' || key.startsWith('touch.part.'))) {
        // Validate the hidden default too. It cannot authorize an endpoint.
        const base = key === 'pose.base';
        checkOptions(action, base, key);
        assert.ok(duration(action) <= (base ? 60000 : 3000), key + ' duration');
        physicalCells(m, action);
      }
      if (idle.includes(key)) {
        checkOptions(action, false, key);
        assert.ok(duration(action) <= 60000, key + ' duration');
      }
    }
    choices.set(key, actions);
  }
  for (const [key, id] of Object.entries(m.defaults ?? {})) {
    assert.ok(!directOnly.has(key) && !key.startsWith('roam.') && typeof id === 'string', key + ' default');
    assign(key, [clip(id)]);
  }
  for (const [key, entry] of Object.entries(m.events)) {
    if (key.startsWith('roam.')) assert.ok(roam.some(group => group.includes(key)), key);
    if (Array.isArray(entry)) {
      assert.ok(idle.includes(key) && entry.length >= 1 && entry.length <= 8 &&
        entry.every(id => typeof id === 'string'), key + ' variants');
      assign(key, entry.map(clip));
    } else {
      if (typeof entry !== 'string') {
        keys(entry, 'reaction');
        assert.equal(typeof entry.reaction, 'string', key + ' reaction');
        if (key !== 'touch.pat' && !key.startsWith('touch.part.')) {
          assert.equal(m.reactions?.[entry.reaction]?.fx ?? 'none', 'none', key + ' fx');
        }
      }
      assign(key, [resolve(entry)]);
    }
  }
  checkRoam(m.events, clip);
  checkLedge(m);
  checkIndependentClips(m, clip);
  const has = key => choices.has(key);
  assert.ok(has('pose.base'), 'missing pose.base');
  const variants = key => {
    assert.ok(has(key), 'missing event ' + key);
    return choices.get(key);
  };
  // A single lookup provides the first binding for existing preview callers.
  // Coverage and ownership checks need all resolved choices in author order.
  const event = key => variants(key)[0];
  const manual = (m.manual ?? []).map(item => {
    keys(item, 'name clip reaction');
    assert.notEqual('clip' in item, 'reaction' in item);
    if ('reaction' in item) assert.equal(m.reactions?.[item.reaction]?.fx ?? 'none', 'none', 'manual fx');
    const action = resolve(item.clip ?? item);
    assert.ok(!roles.has(action) || roles.get(action) === 'show', 'manual incompatible clip reuse');
    return action;
  });
  assert.equal(has('invite.offer'), has('invite.hit'), 'paired invitation');
  const echo = ['echo.first', 'echo.second', 'echo.third'].filter(has);
  assert.ok(echo.length === 0 || echo.length === 3, 'incomplete echo bindings');
  checkChains(m, choices, manual);
  if (has('invite.offer')) manual.unshift(event('invite.offer'));
  // Only reachable variants count. The four play events share one limit.
  let playCount = 0;
  const autonomy = idle.filter(has).flatMap(key => {
    const actions = choices.get(key);
    if (play.has(key)) playCount += actions.length;
    return actions;
  });
  assert.ok(playCount <= 8, 'play intent limit');
  assert.equal(new Set(autonomy).size, autonomy.length, 'duplicate idle clip');
  return { event, variants, manual, autonomy };
}
