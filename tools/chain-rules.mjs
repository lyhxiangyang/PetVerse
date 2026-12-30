// Chain declarations resolve part identities. Clip names and artwork are
// deliberately irrelevant here. The author tool separately checks raw and
// rasterized alpha for every ordinary and reduced base tile.
import assert from 'node:assert/strict';

export const chainKeys = ['chain.pair', 'chain.repeat'];

function spans({ rect, closed = [true, true, false, false] }, axis, value) {
  return (value > rect[axis] || (closed[axis] && value === rect[axis])) &&
    (value < rect[axis + 2] || (closed[axis + 2] && value === rect[axis + 2]));
}

// Both the rectangle and the anchor are unflipped artwork coordinates.
// Test a reflected boundary directly to avoid rounding in 1 - (1 - u).
export function hitPart(group, u, v, flipped = false) {
  return group.find(zone => {
    if (!spans(zone, 1, v)) return false;
    if (!flipped) return spans(zone, 0, u);
    const { rect: [l, , r], closed = [true, true, false, false] } = zone;
    return (u < 1 - l || (closed[0] && u === 1 - l)) && (u > 1 - r || (closed[2] && u === 1 - r));
  })?.part;
}

// Rectangles can win only on an edge or in an open interval between edges.
// Include exact edges (closed) and exclude the outer 1.0 input boundary.
function winners(group) {
  const samples = axis => {
    const edges = [...new Set([0, 1, ...group.flatMap(z => [z.rect[axis], z.rect[axis + 2]])])].sort((a, b) => a - b);
    return edges.slice(0, -1).flatMap((x, i) => [x, (x + edges[i + 1]) / 2]).filter(x => x < 1);
  };
  const parts = new Set(), ys = samples(1);
  for (const x of samples(0)) {
    const column = group.filter(z => spans(z, 0, x));
    for (const y of ys) {
      const winner = column.find(z => spans(z, 1, y));
      if (winner) parts.add(winner.part);
    }
  }
  return parts;
}

// Only these events can display touchable zones. For example, chat.open
// and the airborne phases cannot establish access to an otherwise hidden part.
const touchable = new Set([
  'pose.base', 'pose.rest', 'pose.stand', 'travel.walk', 'travel.run',
  'land', 'land.entry', 'land.place_ledge', 'land.catch_ledge', 'land.climb',
  'land.hard', 'land.glide', 'land.soft', 'land.throw', 'roam.fly.ready', 'roam.hop.ready',
  'touch.pat', 'hover.greet', 'invite.timeout', 'reunion.calm', 'reunion.play',
  'chat.greet', 'chat.affection', 'chat.joke',
  'idle.look', 'idle.play', 'idle.rest', 'idle.hop', 'idle.tidy', 'idle.stretch', 'idle.roll', 'idle.wave', 'idle.surprise',
  'answer.cozy', 'answer.tidy', 'answer.breeze', 'answer.spark', 'answer.look', 'answer.tap',
  'answer.gaze', 'answer.rest', 'answer.surprise', 'answer.hop', 'answer.roll', 'answer.stretch',
]);

function reachableParts(m, choices, manual) {
  const pending = [...manual], seen = new Set(), parts = new Set();
  for (const [key, actions] of choices) {
    if (touchable.has(key)) pending.push(...actions);
  }
  // A part action may expose a second posture, but cannot seed its own cycle.
  while (pending.length) {
    const { zones } = pending.pop();
    if (zones === undefined || seen.has(zones)) continue;
    seen.add(zones);
    const group = m.zones?.[zones];
    assert.ok(Array.isArray(group) && group.length >= 1 && group.length <= 64, 'chain zone set');
    for (const part of winners(group)) {
      if (!parts.has(part)) pending.push(...(choices.get('touch.part.' + part) ?? []));
      parts.add(part);
    }
  }
  return parts;
}

export function checkChains(m, choices, manual) {
  for (const key of choices.keys()) {
    if (key.startsWith('chain.')) assert.ok(chainKeys.includes(key), 'unknown ' + key);
  }
  const needed = new Set();
  if ('chains' in m) {
    assert.ok(Array.isArray(m.chains) && m.chains.length >= 1 && m.chains.length <= 16, 'chain count');
    const base = m.zones?.[choices.get('pose.base')[0].zones];
    assert.ok(Array.isArray(base), 'chain base zones');
    const parts = reachableParts(m, choices, manual), sources = new Set();
    for (const rule of m.chains) {
      assert.deepEqual(Object.keys(rule).sort(), ['at', 'from', 'mark', 'to'], 'chain fields');
      const { from, to, mark, at } = rule;
      for (const part of [from, to]) {
        const key = 'touch.part.' + part;
        assert.ok(typeof part === 'string' && parts.has(part) && Object.hasOwn(m.events, key), 'chain endpoint ' + key);
      }
      assert.ok(!sources.has(from), 'duplicate chain source');
      sources.add(from);
      assert.ok(['feather', 'star', 'drop', 'ripple', 'ring'].includes(mark), 'chain mark');
      assert.ok(Array.isArray(at) && at.length === 2 && at.every(n => Number.isFinite(n) && n > 0 && n < 1),
        'chain coordinates');
      assert.equal(hitPart(base, ...at), to, 'chain anchor');
      assert.equal(hitPart(base, 1 - at[0], at[1], true), to, 'reflected chain anchor');
      needed.add(from === to ? 'chain.repeat' : 'chain.pair');
    }
  }
  for (const key of chainKeys) assert.equal(choices.has(key), needed.has(key), key + ' incomplete group');
}
