// Small, independent --self-test-pack controls. Both taps use the same
// finite clip. Only the resolved part distinguishes the two rules.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { geometry } from '../assets/tools/geometry.mjs';
import { copy, decode, encode, tile } from '../assets/tools/png.mjs';
import { fields } from './native-pack.mjs';

export const chainStages = ['leftChain', 'repeatOnly', 'oldChain', 'partialChain', 'openEdge',
  'shadowed', 'defaultPart', 'ordinaryHole', 'reducedHole', 'equalBeats'];

export function authorChain(stage) {
  assert.ok(chainStages.includes(stage));
  const layout = { cell: 128, columns: 3, rows: 2, baseline: 112 };
  const { files, sha256 } = geometry(layout);
  const manifest = {
    schema: 7, packId: 'e290b1b3-fd6e-4aa1-9eda-386ff917b92c', version: '1.0.0',
    displayName: '纸船', defaultName: '纸船', facing: 'left', ...layout, sha256,
    actions: [
      { id: 'base', frames: [0], fps: 1, loop: true, reduced: 2, zones: 'deck' },
      { id: 'touch', frames: [4, 1, 5, 0], ms: [60, 120, 140, 80], reduced: 5 },
      { id: 'fold', frames: [3, 4, 0], ms: [60, 80, 410], reduced: 4 },
      { id: 'turn', frames: [5, 3, 0], ms: [180, 220, 1400], reduced: 3 },
    ],
    zones: { deck: [
      { part: 'flag', rect: [.30, .28, .55, .54] },
      { part: 'bow', rect: [.31, .6, .4, .8] },
      { part: 'bow', rect: [.20, .6, .288, .8], closed: [true, true, true, false] },
    ] },
    reactions: { shine: { clip: 'touch', fx: 'spark' }, love: { clip: 'touch', fx: 'heart' } },
    events: {
      'pose.base': 'base', 'touch.part.flag': { reaction: 'shine' }, 'touch.part.bow': { reaction: 'love' },
      'chain.pair': 'fold', 'chain.repeat': 'turn',
    },
    chains: [
      { from: 'flag', to: 'bow', mark: 'ring', at: [.288, .7] },
      { from: 'bow', to: 'bow', mark: 'star', at: [.32, .72] },
    ],
  };
  const { events, zones, chains } = manifest;
  if (stage === 'partialChain' || stage === 'repeatOnly') delete events['chain.pair'];
  if (stage === 'repeatOnly') chains.shift();
  if (stage === 'oldChain') manifest.schema = 6;
  if (stage === 'openEdge') zones.deck[2].closed[2] = false;
  if (stage === 'shadowed') zones.deck.unshift({ part: 'blank', rect: [.26, .65, .3, .74] });
  if (stage === 'defaultPart') {
    delete events['touch.part.flag'];
    manifest.defaults = { 'touch.part.flag': 'touch' };
  }
  // Pixel-only failures MUST pass raw manifest compilation and digest checks.
  if (['ordinaryHole', 'reducedHole', 'equalBeats'].includes(stage)) {
    const atlas = decode(files['atlas.png']);
    if (stage === 'equalBeats') {
      copy(atlas, tile(atlas, 3, layout.cell), layout.cell, layout.cell);
    } else {
      const left = stage === 'reducedHole' ? 256 : 0;
      for (let y = 84; y < 96; ++y) {
        const i = (y * atlas.width + left + 32) * 4;
        atlas.data.fill(0, i, i + 40);
      }
    }
    files['atlas.png'] = encode(atlas);
    sha256['atlas.png'] = createHash('sha256').update(files['atlas.png']).digest('hex');
  }
  return { manifest, files };
}

export function checkChainPreview(report, stage, mac) {
  const pair = stage === 'leftChain';
  const tiles = [4, 4, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 0, 0, 0];
  // Without drag.hold the safe pose uses base.reduced (2). Normal playback returns to frame 0.
  fields(report, {
    menu: [], menu_clip: '', menu_tiles: [], reduced_tiles: [], hold_tile: 2,
    face_clip: 'touch', face_tiles: tiles, zone_clip: 'touch', zone_tiles: tiles, end_clip: 'base',
  }, stage + ' ');
  if (mac) {
    fields(report, {
      face_flipped: false, zone_flipped: false, turned_zone_flipped: true, turned_zone_clip: 'touch',
      turned_zone_tiles: tiles, opposite_clip: 'base', reunion_clip: '',
    }, stage + ' ');
    for (const probe of ['face', 'zone', 'turned_zone']) {
      // At 400 ms the first action has just finished. A still base has no
      // other deadline. The flag cannot issue a hint in the repeat-only case.
      const deadline = probe !== 'face' || pair ? 6000 : 0;
      fields(report, {
        [probe + '_next_ms']: [60, 1, 120, 111, 110, 1, 140, 121, 120, 31, 30, 1, 80, 1, deadline],
        [probe + '_clips']: [...Array(14).fill('touch'), 'base'],
      }, stage + ' ');
    }
  } else {
    fields(report, { chain_probes: pair ? 2 : 1, speech_queries: 0 }, stage + ' ');
  }
}
