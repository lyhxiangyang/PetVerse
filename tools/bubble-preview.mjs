// Author fixtures for --self-test-pack. Independent IDs, no other game,
// and an extra reduced-only cell make capability and image checks observable.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { geometry } from '../assets/tools/geometry.mjs';
import { copy, decode, encode, surface, tile } from '../assets/tools/png.mjs';

export const bubbleStages = [
  'bubbleOnly', 'oldBubble', 'partialBubble', 'defaultBubble', 'sharedBubble', 'loopBubble',
  'fastBubble', 'aliasBubble', 'sameBubble', 'mirrorBubble', 'nearBubble', 'emptyBubble', 'stillBubble', 'sameOutcome',
  'sameStill',
];

export function authorBubble(stage) {
  assert.ok(bubbleStages.includes(stage));
  const layout = { cell: 128, columns: 3, rows: 2, baseline: 112 };
  const { files, sha256 } = geometry(layout);
  const lift = { id: 'float', frames: [1, 2], ms: [80, 220], reduced: 5 };
  const pop = { id: 'splash', frames: [3, 4], ms: [1720, 80], reduced: 4 };
  const events = { 'pose.base': 'base', 'bubble.lift': lift.id, 'bubble.pop': pop.id };
  const manifest = {
    schema: 7, packId: 'd849ea88-47ad-495c-9c7d-e8399e83f1e4', version: '1.0.0',
    displayName: '风铃', defaultName: '风铃', ...layout, sha256,
    actions: [{ id: 'base', frames: [0], fps: 1, loop: true }, pop, lift], events,
  };
  if (stage === 'oldBubble') manifest.schema = 6;
  if (stage === 'partialBubble') delete events['bubble.pop'];
  if (stage === 'defaultBubble') {
    manifest.defaults = { 'bubble.pop': pop.id };
    delete events['bubble.pop'];
  }
  if (stage === 'sharedBubble') events['bubble.pop'] = lift.id;
  if (stage === 'loopBubble') pop.loop = true;
  if (stage === 'fastBubble') lift.ms = [79, 221];
  if (stage === 'aliasBubble') manifest.cellMap = [0, 1, 1, 3, 4, 5];

  // Keep the same valid bindings and recompute the digest after every
  // pixel mutation. The first beat has an asymmetric upper-left marking.
  const atlas = decode(files['atlas.png']);
  const { cell } = layout;
  const put = (i, image) => copy(atlas, image, (i % 3) * cell, Math.floor(i / 3) * cell);
  const first = tile(atlas, 1, cell);
  for (let y = 24; y < 60; ++y) first.data.fill(0xff, (y * cell + 32) * 4, (y * cell + 64) * 4);
  put(1, first);
  if (stage === 'sameBubble' || stage === 'nearBubble') {
    if (stage === 'nearBubble') first.data.writeUInt32BE(0x000000ff, (64 * cell + 64) * 4);
    put(2, first);
  }
  if (stage === 'mirrorBubble') {
    const mirror = surface(cell, cell);
    for (let i = 0; i < cell * cell; ++i) {
      mirror.data.writeUInt32BE(first.data.readUInt32BE(i * 4), (i ^ (cell - 1)) * 4);
    }
    put(2, mirror);
  }
  if (stage === 'emptyBubble') put(3, surface(cell, cell));
  if (stage === 'stillBubble') put(5, surface(cell, cell));
  if (stage === 'sameOutcome') {
    put(3, first);
    put(4, tile(atlas, 2, cell));
  }
  if (stage === 'sameStill') put(5, tile(atlas, 4, cell));
  files['atlas.png'] = encode(atlas);
  sha256['atlas.png'] = createHash('sha256').update(files['atlas.png']).digest('hex');
  return { manifest, files };
}
