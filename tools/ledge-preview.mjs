// Small author packs for --self-test-pack. Both negative controls compile:
// the host must distinguish decoded pixels, even with matching PNG digests.
import { createHash } from 'node:crypto';
import { encode, surface, tile } from '../assets/tools/png.mjs';

const cell = 128;
const sha256 = bytes => createHash('sha256').update(bytes).digest('hex');

function swatches(mode) {
  const atlas = surface(3 * cell, cell);
  for (let y = 16; y < 112; ++y) {
    for (let x = 24; x < 104; ++x) {
      const i = y * atlas.width + x;
      const mark = x < 54 && y < 64;
      const color = mark ? 0x9544dfff : 0xffca31ff;
      atlas.data.writeUInt32BE(0xffae43ff, i * 4);
      atlas.data.writeUInt32BE(color, (i + cell) * 4);
      const offset = mode === 'mirror' ? cell - 1 - 2 * x : 0;
      atlas.data.writeUInt32BE(mode === 'distinct' ? 0x638feeff : color, (i + 2 * cell + offset) * 4);
    }
  }
  return { 'atlas.png': encode(atlas), 'portrait.png': encode(tile(atlas, 0, cell)) };
}

export function authorScene(stage) {
  const bridge = stage === 'bridge';
  const mode = stage === 'sameArt' ? 'same' : stage === 'mirrorArt' ? 'mirror' : 'distinct';
  const files = swatches(mode);
  const manifest = {
    schema: 6, version: '1.0.0',
    packId: bridge ? '1c2a3bb2-6ba8-476b-a236-0d14e30bf1f2' : '9206a0aa-1b23-4b82-af52-d41702ee47c8',
    displayName: '色块', defaultName: '色块', cell, columns: 3, rows: 1, baseline: 112,
    sha256: Object.fromEntries(Object.entries(files).map(([name, bytes]) => [name, sha256(bytes)])),
    actions: [{ id: 'base', frames: [0], fps: 1, loop: true }],
    events: { 'pose.base': 'base' },
  };
  // Independent clip names. No flight, motion, point, menu or touch bindings.
  const clips = bridge ? [
    ['cross.land', 'stop', 350], ['cross.ready', 'start', 420], ['cross.air', 'arc', 300],
  ] : [['ledge.fish', 'wait', 800]];
  for (const [key, id, ms] of clips) {
    manifest.actions.push({ id, frames: [1, 2], ms: [100, ms - 100], reduced: 1 });
    manifest.events[key] = id;
  }
  return { manifest, files };
}
