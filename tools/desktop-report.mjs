import assert from 'node:assert/strict';
import { fields } from './native-pack.mjs';

// SINGLE uses only ordinary synthetic windows in host self-tests. A PREVIEW
// caret/IME fixture must never count towards the host's precision claims.
export function checkDesktopReplay(actual, mac) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a desktop object');
  assert.equal(typeof mac, 'boolean', 'desktop platform');
  const runtime = mac ? 'macos' : actual.runtime === 'wine' ? 'wine' : 'windows';
  const required = {
    api: 1, events: 102, runtime, input: 'synthetic', precision: 'unavailable',
    packs: ['starmoon', 'qingya'], sizes: [96, 104], exact_frames: 0,
    // [age when submitted, elapsed since submission, SAFE]. A zero step
    // must not renew the sample. Failed observations are not empty desktops.
    safety: [[100, 399, true], [100, 400, false], [101, 0, false], [0, 0, true]],
    reset: true, risk: true, hidden: true, protected: true,
    touch: true, drag: true, windows: true, switch: true,
    // [phase, first-seen ticket alias, visible choices]. Re-read STATE
    // after the old choice fails. The reply must keep its new ticket.
    dialog: [[7, 1, 2], [8, 2, 0], [8, 2, 0], [0, 0, 0]], stale: -7,
    timeout: true, interrupt: true, focus: true, collection: true, forget: true, isolated: true,
  };
  fields(actual, required, 'desktop.');
  const { daily, gift, memory } = actual;
  const scene = n => Number.isInteger(n) && n >= 3 && n <= 7;
  assert.ok(Array.isArray(daily) && daily.length === 2 && scene(daily[0]) && scene(daily[1]), 'desktop.daily');

  // [pending, stars, leaves, letters]. Index 1..3 comes from the observed
  // gift, not from a character ID. A reopen must not pay it a second time.
  assert.ok(Number.isInteger(gift) && gift >= 1 && gift <= 3, 'desktop.gift');
  const settled = [false, 0, 0, 0].with(gift, 1);
  fields(actual, { trip: [[false, 0, 0, 0], [true, 0, 0, 0], settled, settled] }, 'desktop.');

  // [options, calm, play, correction]. Require an actual observation before
  // sharing, persistence of the correction and complete removal on revoke.
  const calm = memory?.[1]?.[1], play = memory?.[1]?.[2], correction = memory?.[2]?.[3];
  const count = n => Number.isInteger(n) && n >= 0 && n <= 20 && !Object.is(n, -0);
  assert.ok(count(calm) && count(play) && calm + play > 0 && [1, 2].includes(correction), 'desktop.memory');
  const off = [15, 0, 0, 0], corrected = [63, calm, play, correction];
  fields(actual, { memory: [off, [31, calm, play, 0], corrected, corrected, off] }, 'desktop.');
  const keys = [...Object.keys(required), 'daily', 'gift', 'trip', 'memory'];
  assert.ok(Object.keys(actual).length === keys.length && keys.every(key => Object.hasOwn(actual, key)),
    'unexpected desktop data');
  return runtime;
}

// The complete report can still diagnose all pixel and storage problems on
// Wine before rejecting the compatibility run. Standalone native checks fail too.
export function checkDesktop(actual, mac) {
  assert.notEqual(checkDesktopReplay(actual, mac), 'wine', 'desktop.runtime requires a native host');
}
