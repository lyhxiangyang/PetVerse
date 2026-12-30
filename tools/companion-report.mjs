// Compare the finished composite with the unmarked, trusted pose.base.
// Never use a submitted trace, background swatch or peer as the reference.
import assert from 'node:assert/strict';
import { lstatSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { doubledBody, filteredEdge, originalSprite, premultiply, readCell, reference } from './cell-report.mjs';
import { fields } from './native-pack.mjs';
import { companionArt } from './roam-report.mjs';

export function checkCompanion(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a companion object');
  const required = {
    api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    autonomous: true, cross: true, return: true, pat: true, catch: true, lift: true, pop: true,
    demo: true, listen: true, replay: true, double: true, drag: true, timing: true, stale: true,
    interrupt: true, exclusive: true, capability: true, mirror: true, privacy: true, reduced: true,
  };
  fields(actual, required, 'companion.');
  assert.ok(Object.keys(actual).length === Object.keys(required).length &&
    Object.keys(required).every(key => Object.hasOwn(actual, key)), 'unexpected companion data');
}

// Both sizes and both facings must support the whole contact disk, including
// the centre 3x3, even on base cells which never appear in these 16 pictures.
const checked = new WeakSet();
export function checkCompanionSupport(poses) {
  assert.ok(poses.length, 'missing pose.base');
  for (const { cell, physical } of poses) {
    for (const size of [96, 104]) for (const scale of [1, 2]) {
      const side = size * scale, pixels = reference(cell, side);
      for (const left of [false, true]) {
        const cx = (left ? 0.45 : 0.55) * side, cy = 0.72 * side;
        for (let y = Math.floor(cy) - 10 * scale; y <= cy + 10 * scale; y++) {
          for (let x = Math.floor(cx) - 10 * scale; x <= cx + 10 * scale; x++) {
            if (Math.hypot(x + 0.5 - cx, y + 0.5 - cy) > 10 * scale) continue;
            const i = 4 * (y * side + (left ? side - 1 - x : x));
            assert.ok(pixels[i + 3] >= 8, 'unsupported pose.base cell ' + physical + ' at ' + side + 'px');
          }
        }
      }
    }
  }
}

function difference(actual, i, source, j) {
  const alpha = actual[i + 3] - source[j + 3];
  let peak = Math.abs(alpha);
  for (let c = 0; c < 3; c++) {
    const delta = actual[i + c] - source[j + c];
    peak = Math.max(peak, Math.abs(delta), Math.abs(delta - alpha));
  }
  return peak;
}

// Core Graphics aligns pixel centres at 1x. At 2x, a few transparent
// samples beside the silhouette have low but nonzero signed-filter coverage.
// Require its predicted colour and alpha, never a free background tolerance.
function matchBody({ cell, physical }, actual, side, left, mac, aligned, best) {
  const source = reference(cell, side, aligned);
  const cx = side * (left ? 0.45 : 0.55), cy = side * 0.72, scale = side / 104;
  const limit = mac ? (aligned ? 24 : 48) : 8;
  let error = 0, alpha = 0;
  for (let y = 0; y < side; y++) {
    const dy = y + 0.5 - cy;
    for (let x = 0; x < side; x++) {
      const col = left ? side - 1 - x : x;
      const i = 4 * (y * side + x), j = 4 * (y * side + col);
      const dx = x + 0.5 - cx;
      if (dx * dx + dy * dy <= 100 * scale * scale) {
        if (source[j + 3] < 8 || actual[i + 3] !== source[j + 3]) return;
        continue;
      }
      const delta = difference(actual, i, source, j);
      if (delta > limit || (dx * dx + dy * dy <= 144 * scale * scale && delta > 24)) return;
      if (!source[j + 3] && actual[i + 3]) {
        if (!mac || actual[i + 3] > 24) return;
        const step = aligned ? scale : 1;
        const edge = filteredEdge(cell, Math.floor(col / step), Math.floor(y / step), side / step);
        if (!edge[3] || edge.some((v, c) => Math.abs(actual[i + c] - v) > 2)) return;
      }
      error += delta;
      alpha += source[j + 3];
    }
    if (error >= best) return;
  }
  if (alpha && error <= alpha * (mac ? 0.025 : 0.005)) return { source, physical, error };
}

// Sample the small disk in display coordinates. Only the *body* is
// reflected. The highlight and order of the three beats stay screen-relative.
function samples(actual, source, side, left) {
  const points = [], scale = side / 104;
  const cx = (left ? 0.45 : 0.55) * side, cy = 0.72 * side;
  for (let row = Math.floor(cy) - 10 * scale; row <= cy + 10 * scale; row++) {
    for (let col = Math.floor(cx) - 10 * scale; col <= cx + 10 * scale; col++) {
      const x = (col + 0.5 - cx) / scale, y = (row + 0.5 - cy) / scale;
      const r = Math.hypot(x, y);
      if (r > 10) continue;
      const i = 4 * (row * side + col), j = 4 * (row * side + (left ? side - 1 - col : col));
      const red = actual[i], green = actual[i + 1], blue = actual[i + 2];
      const delta = difference(actual, i, source, j);
      points.push({
        x, y, r, delta, brightness: (red + green + blue) / 3,
        // The bubble leaves the coat visible through a ~20% cyan wash.
        washError: Math.max(Math.abs(red - 0.8 * source[j] - 28), Math.abs(green - 0.8 * source[j + 1] - 45),
          Math.abs(blue - 0.8 * source[j + 2] - 50)),
        warm: red > 224 && green > 155 && red >= green - 5 && blue <= 240 && delta > 18,
        dark: red < 145 && green < 120 && blue < 165,
        light: red > 210 && green > 200 && blue > 135,
        gold: red > 220 && green > 150 && green < 225 && blue < 120,
        cyan: red < 195 && green > 184 && blue > 209 && blue - red > 45,
        lilac: red > 160 && green < 211 && blue > 210 && blue - green > 30,
        white: red > 220 && green > 220 && blue > 210,
      });
    }
  }
  return points;
}

function invitation(points, area, name) {
  // A raised dot moves vertically. Recover its centre independently from
  // warm pixels before testing the dark stroke and the rest of its footprint.
  const dots = [-5.7, 0, 5.7].map(x => {
    const fill = points.filter(p => Math.abs(p.x - x) <= 1.8 && p.y >= -3.5 && p.y <= 2.4 && p.warm);
    assert.ok(fill.length >= 3 * area && fill.some(p => p.delta > 36), name + ': missing warm dot at ' + x);
    const shift = fill.reduce((sum, p) => sum + p.x - x, 0) / fill.length;
    const y = fill.reduce((sum, p) => sum + p.y, 0) / fill.length;
    assert.ok(Math.abs(shift) <= 0.7 && y >= -2.1 && y <= 1.1, name + ': dot position at ' + x);
    const distance = p => Math.hypot(p.x - x, p.y - y);
    const edge = points.filter(p => p.dark && p.delta > 24 && distance(p) >= 1.4 && distance(p) <= 3.2);
    assert.ok(edge.length >= 5 * area, name + ': missing dot outline at ' + x);
    return distance;
  });
  assert.ok(points.every(p => p.delta <= 24 || dots.some(distance => distance(p) <= 3.8)),
    name + ': unexpected ink outside three dots');
}

function ring(points, area, bubble, name) {
  // Require a continuous bright annulus, not just a plausible total area.
  const band = points.filter(p => bubble ? p.r >= 6.1 && p.r <= 8.4 && (p.cyan || p.lilac) :
    p.r >= 7 && p.r <= 8.8 && p.light);
  const sectors = new Set(band.map(p => Math.floor(Math.atan2(p.y, p.x) * 6 / Math.PI)));
  const radius = band.reduce((sum, p) => sum + p.r, 0) / band.length;
  assert.ok(band.length >= 30 * area && band.length <= 85 * area && sectors.size === 12 &&
    band.filter(p => p.delta > 36).length >= 24 * area, name + ': incomplete bright ring');
  assert.ok(Math.abs(radius - (bubble ? 7.25 : 7.95)) < 0.5, name + ': ring radius');
  const edge = points.filter(p => p.r > (bubble ? 7.7 : 8.5) && p.dark && p.delta > 32);
  assert.ok(edge.length >= 8 * area, name + ': missing ring outline');
  if (bubble) {
    const top = band.filter(p => p.y < 0 && p.cyan), bottom = band.filter(p => p.y > 3 && p.lilac);
    const glint = points.filter(p => p.white && p.x < 0 && p.y < -1.5 && p.r < 5.8 && p.delta > 32);
    assert.ok(top.length >= 12 * area && bottom.length >= 6 * area && glint.length >= 3 * area,
      name + ': expected cyan arc, lilac rim and left highlight');
    const window = points.filter(p => p.r < 5.9 && Math.hypot(p.x + 3, p.y + 3.2) > 2.1 &&
      Math.hypot(p.x + 0.55, p.y + 4.6) > 1.7 && Math.hypot(p.x - 3.5, p.y - 3.25) > 1.6);
    assert.ok(window.every(p => p.washError <= 26) &&
      window.reduce((sum, p) => sum + p.washError, 0) <= 12 * window.length, name + ': bubble interior');
    assert.ok(points.every(p => p.r <= 9.5 || p.delta <= 24), name + ': ink beyond bubble rim');
  }
}

function listen(points, area, count, name) {
  const dots = [-4.6, 0, 4.6].map((x, i) => {
    const distance = p => Math.hypot(p.x - x, p.y);
    const middle = points.filter(p => distance(p) < 0.72);
    const dot = points.filter(p => distance(p) <= 1.65);
    // The coat button is itself golden. A single yellow sample does not
    // establish a filled dot, and a bare button is not an empty light.
    if (i < count) {
      assert.ok(middle.every(p => p.gold) && dot.filter(p => p.gold).length >= 3 * area,
        name + ': expected filled beat ' + (i + 1));
    } else {
      const low = Math.min(...middle.map(p => p.brightness));
      assert.ok(middle.some(p => p.dark) && dot.every(p => !p.gold) &&
        dot.some(p => distance(p) > 0.9 && p.brightness >= Math.max(142, low + 40)),
      name + ': expected hollow beat ' + (i + 1));
    }
    assert.ok(dot.filter(p => p.delta > 48).length >= 3 * area, name + ': missing beat ' + (i + 1));
    return distance;
  });
  assert.ok(points.every(p => p.delta <= 24 || p.r >= 5.8 || dots.some(distance => distance(p) <= 2.9)),
    name + ': unexpected ink inside listening ring');
}

export function checkCompanionImages(directory, mac = true) {
  assert.ok(lstatSync(directory).isDirectory(), 'expected a companion directory without a link');
  const files = new Set(readdirSync(directory)), frames = {};
  let side, backing, cue;
  for (const [prefix, pack] of [['star', 'starmoon'], ['qingya', 'qingya']]) {
    const poses = companionArt(pack);
    if (!checked.has(poses)) {
      checkCompanionSupport(poses);
      checked.add(poses);
    }
    for (const phase of ['bubble', 'invite', 'listen', 'two']) for (const left of [false, true]) {
      const name = [prefix, phase, left ? 'left' : 'right'].join('-') + '.png';
      assert.ok(files.delete(name), name + ': missing companion image');
      const image = readCell(join(directory, name), name, 'companion', mac, side);
      side = image.width;
      // A 1x draw on a 2x canvas may repeat the whole image, or only
      // the sprite under a separately drawn 2x cue. Never mix the two.
      const ink = originalSprite(image);
      const doubled = side === 208 && (ink !== image ||
        doubledBody(image.data, { at: [left ? 0.45 : 0.55, 0.72], round: true }));
      const sprite = doubled ? 104 : side;
      backing ??= sprite;
      cue ??= ink.width;
      assert.equal(sprite, backing, name + ': sprite=' + sprite + 'px expected ' + backing + 'px throughout companion');
      assert.equal(ink.width, cue, name + ': inconsistent cue resolution throughout companion');
      const actual = premultiply(ink);
      let best;
      for (const pose of poses) {
        for (const aligned of mac && side === 104 ? [true, false] : [doubled]) {
          const candidate = matchBody(pose, actual, cue, left, mac, aligned, best?.error ?? Infinity);
          if (candidate) best = candidate;
        }
      }
      assert.ok(best, name + ': expected supported pose.base sprite=' + sprite + 'px output=' + side + 'px');
      frames[name] = best.physical;
      const points = samples(actual, best.source, cue, left), area = (cue / 104) ** 2;
      if (phase === 'invite') invitation(points, area, name);
      else {
        ring(points, area, phase === 'bubble', name);
        if (phase !== 'bubble') listen(points, area, phase === 'two' ? 2 : 0, name);
      }
    }
  }
  assert.equal(files.size, 0, 'unexpected companion files');
  return { pixels: side, sprite: backing, cue, frames };
}
