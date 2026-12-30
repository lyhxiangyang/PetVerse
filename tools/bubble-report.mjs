// bubble/ contains ordinary, unflipped body frames. No panel, speech
// outline or marker is part of a frame, so every pixel is checked.
import assert from 'node:assert/strict';
import { lstatSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { doubledBody, premultiply, readCell, reference } from './cell-report.mjs';
import { fields } from './native-pack.mjs';
import { bubbleArt } from './roam-report.mjs';

export function checkBubble(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a bubble object');
  const required = {
    api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    menu: true, hold: true, fixed: true, wind: true, wheel: true, pop: true, timing: true,
    stale: true, interrupt: true, focus: true, reduced: true, mirror: true, privacy: true, exclusive: true,
  };
  fields(actual, required, 'bubble.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected bubble data');
}

// A 104px sprite is scaled to 208px with interpolation disabled. Only
// collapse an exact RGBA grid. Unlike a chain hint, no area is exempt.
function originalSprite(image) {
  if (image.width !== 208 || !doubledBody(image.data)) return image;
  const data = Buffer.alloc(104 * 104 * 4);
  for (let y = 0; y < 104; y++) {
    for (let x = 0; x < 104; x++) {
      data.writeUInt32BE(image.data.readUInt32BE(8 * (y * 208 + x)), 4 * (y * 104 + x));
    }
  }
  return { width: 104, height: 104, data };
}

// At 1x a dark outline can be followed by a much lighter fill. A signed
// filter clips the faint outer pixels to black even when the adjacent
// area average is bright. Predict just these samples from the trusted tile
// with the center-aligned Lanczos-2 weights observed in CG impulse draws.
function filteredEdge(cell, x, y) {
  const step = (cell.width - 1) / (104 - 1);
  const sinc = t => t === 0 ? 1 : Math.sin(Math.PI * t) / (Math.PI * t);
  function sample(p, value) {
    let sum = 0, total = 0;
    for (let i = Math.max(0, Math.ceil((p - 2) * step)); i < cell.width && i < (p + 2) * step; i++) {
      const t = i / step - p, weight = sinc(t) * sinc(t / 2);
      sum += weight * value(i);
      total += weight;
    }
    return Math.max(0, Math.min(255, Math.round(sum / total)));
  }
  return [0, 1, 2, 3].map(c => sample(y, row => sample(x, col => {
    const j = (row * cell.width + col) * 4, a = cell.data[j + 3];
    return c === 3 ? a : Math.round(cell.data[j + c] * a / 255);
  })));
}

// Core Graphics high-quality scaling reaches slightly beyond a box filter
// (observed alpha 21 beside 164 at 2x). Only a directly adjacent source
// pixel can explain this fringe. Never grant a blanket background allowance.
function fringe(actual, expected, i, side, macTile) {
  const a = actual[i + 3];
  if (a > 24) return false;
  const x = i / 4 % side, y = Math.floor(i / 4 / side);
  for (let row = Math.max(0, y - 1); row <= Math.min(side - 1, y + 1); row++) {
    for (let col = Math.max(0, x - 1); col <= Math.min(side - 1, x + 1); col++) {
      const j = (row * side + col) * 4, coverage = expected[j + 3];
      if (coverage < 4 * a) continue;
      if (macTile) return filteredEdge(macTile, x, y).every((v, c) => Math.abs(actual[i + c] - v) <= 2);
      if ([0, 1, 2].every(c =>
        Math.abs(actual[i + c] - expected[j + c] * a / coverage) <= 2)) return true;
    }
  }
  return false;
}

// Bound both local substitutions and whole-frame changes in premultiplied
// RGBA. Check the visible difference on both black and white backgrounds.
function matches(actual, expected, side, macTile) {
  let alpha = 0, error = 0;
  for (let i = 0; i < expected.length; i += 4) {
    const da = actual[i + 3] - expected[i + 3];
    if (!expected[i + 3] && da && !fringe(actual, expected, i, side, macTile)) return false;
    let diff = Math.abs(da);
    for (let c = 0; c < 3; c++) {
      const delta = actual[i + c] - expected[i + c];
      diff = Math.max(diff, Math.abs(delta), Math.abs(delta - da));
    }
    if (diff > 56) return false;
    alpha += expected[i + 3];
    error += diff;
  }
  return alpha > 0 && error <= 0.04 * alpha;
}

export function checkBubbleImages(directory, mac = true) {
  assert.ok(lstatSync(directory).isDirectory(), 'expected a bubble directory without a link');
  const files = new Set(readdirSync(directory));
  let side, backing;
  for (const [prefix, pack] of [['star', 'starmoon'], ['qingya', 'qingya']]) {
    for (const { kind, beat, cell, nearest } of bubbleArt(pack)) {
      const name = [prefix, kind, beat].join('-') + '.png';
      assert.ok(files.delete(name), name + ': missing bubble image');
      const image = readCell(join(directory, name), name, 'bubble', mac, side);
      side = image.width;
      const sprite = originalSprite(image), doubled = sprite !== image;
      const expected = reference(cell, sprite.width, doubled);
      assert.ok(matches(premultiply(sprite), expected, sprite.width, doubled ? cell : null) && nearest(sprite),
        name + ': expected the unmirrored bubble beat sprite=' + sprite.width + 'px output=' + side + 'px');
      backing ??= sprite.width;
      assert.equal(sprite.width, backing, name + ': sprite=' + sprite.width + 'px expected ' + backing + 'px throughout bubble');
    }
  }
  assert.equal(files.size, 0, 'unexpected bubble files');
}
