// The host supplies only a finished PNG. Compare against the trusted raw
// cells, not another screenshot, filenames alone, or the candidate's assets.
import assert from 'node:assert/strict';
import { lstatSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { decode } from '../assets/tools/png.mjs';
import { fields } from './native-pack.mjs';
import { chainArt } from './roam-report.mjs';

export function checkChain(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a chain object');
  const required = {
    api: 1, events: 100, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    pair: true, repeat: true, expiry: true, timing: true, interrupt: true, hover: true,
    rewards: true, reduced: true, mirror: true, hit: true, reunion: true, answers: true, privacy: true,
  };
  fields(actual, required, 'chain.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected chain data');
}

function premultiply({ data }) {
  const out = Buffer.alloc(data.length);
  for (let i = 0; i < out.length; i += 4) {
    const alpha = out[i + 3] = data[i + 3];
    for (let c = 0; c < 3; c++) out[i + c] = Math.round(data[i + c] * alpha / 255);
  }
  return out;
}

// Integrate pixel coverage within one isolated square cell. Compare in
// premultiplied space so invisible RGB cannot become a marker.
const scaled = new WeakMap();
function reference(cell, side) {
  if (!scaled.has(cell)) scaled.set(cell, new Map());
  const sizes = scaled.get(cell);
  if (sizes.has(side)) return sizes.get(side);
  const src = premultiply(cell), n = cell.width;
  const out = Buffer.alloc(side * side * 4);
  const weights = Array.from({ length: side }, (_, p) => {
    const lo = p * n, hi = lo + n, taps = [];
    for (let i = Math.floor(lo / side); i * side < hi; i++) {
      taps.push([i, Math.min(hi, (i + 1) * side) - Math.max(lo, i * side)]);
    }
    return taps;
  });
  let dst = 0;
  for (const rows of weights) {
    for (const cols of weights) {
      const sums = [0, 0, 0, 0];
      for (const [y, h] of rows) {
        for (const [x, w] of cols) {
          const offset = (y * n + x) * 4;
          for (let c = 0; c < 4; c++) sums[c] += w * h * src[offset + c];
        }
      }
      for (const sum of sums) out[dst++] = Math.round(sum / (n * n));
    }
  }
  sizes.set(side, out);
  return out;
}

// Permit normal high-quality native resampling outside the 20 pt mark.
// Reject local substitutions as well as diffuse recoloring. On an ending
// there is no exclusion at all, even over the former contact point.
function matches(actual, source, side, hint) {
  const scale = side / 104;
  let alpha = 0, error = 0;
  let ink = 0, light = 0, dark = 0, supported = 0, gold = 0, blue = 0;
  let dx = 0, dy = 0, xy = 0, xx = 0, yy = 0;
  const cx = hint ? hint.at[0] * 104 : 0, cy = hint ? hint.at[1] * 104 : 0;
  if (hint && source[4 * (Math.floor(cy * scale) * side + Math.floor(cx * scale)) + 3] < 8) return false;
  for (let i = 0; i < actual.length; i += 4) {
    const diff = Math.max(Math.abs(actual[i] - source[i]), Math.abs(actual[i + 1] - source[i + 1]),
      Math.abs(actual[i + 2] - source[i + 2]), Math.abs(actual[i + 3] - source[i + 3]));
    const x = (i / 4 % side + 0.5) / scale - cx;
    const y = (Math.floor(i / 4 / side) + 0.5) / scale - cy;
    if (!hint || Math.abs(x) > 10 || Math.abs(y) > 10) {
      if (diff > 56 || (!source[i + 3] && actual[i + 3] > 16)) return false;
      alpha += source[i + 3];
      error += diff;
    } else {
      // Overlay composition cannot punch a hole through the animal.
      if (actual[i + 3] < source[i + 3] - 56) return false;
      if (diff < 56 || actual[i + 3] < 128) continue;
      ink++;
      if (source[i + 3] >= 128) supported++;
      const luminance = (actual[i] + 2 * actual[i + 1] + actual[i + 2]) / 4;
      if (luminance >= 180) light++;
      if (luminance <= 115) dark++;
      if (actual[i] > 210 && actual[i + 1] > 155 && actual[i + 2] < 155) gold++;
      if (actual[i] < 160 && actual[i + 1] > 170 && actual[i + 2] > 190) blue++;
      dx += x;
      dy += y;
      xy += x * y;
      xx += x * x;
      yy += y * y;
    }
  }
  if (alpha === 0 || error > 0.04 * alpha) return false;
  if (!hint) return true;

  // Area and centroid use points, so both backing scales have the same
  // bounds. The two star-pet hints share one paw. Use the tilt of the
  // feather, gold star, tall drop and wide ripple to reject swapped marks
  // even when pasted at the right anchor on the right pose.
  const area = scale * scale;
  if (ink < 32 * area || ink > 300 * area || supported < 24 * area ||
      light < 3 * area || dark < 3 * area || Math.hypot(dx, dy) > 2.5 * ink) return false;
  const tilt = xy / ink - (dx / ink) * (dy / ink);
  const width = xx / ink - (dx / ink) ** 2, height = yy / ink - (dy / ink) ** 2;
  if (hint.mark === 'feather') return tilt < -3;
  if (Math.abs(tilt) >= 3) return false;
  if (hint.mark === 'star') return gold >= 12 * area && Math.abs(width - height) < 4;
  if (blue < 8 * area) return false;
  return hint.mark === 'drop' ? height > width : hint.mark === 'ripple' && width > height;
}

export function checkChainImages(directory, mac = true) {
  assert.ok(lstatSync(directory).isDirectory(), 'expected a chain directory without a link');
  const files = new Set(readdirSync(directory));
  let side;
  for (const [prefix, pack] of [['star', 'starmoon'], ['qingya', 'qingya']]) {
    for (const rule of chainArt(pack)) {
      for (const phase of ['hint', 'end']) {
        const name = [prefix, rule.kind, phase].join('-') + '.png';
        assert.ok(files.delete(name), name + ': missing chain image');
        let image;
        try {
          image = decode(readRegular(join(directory, name), 8), false, (w, h) => {
            assert.ok(w === h && (w === 104 || (mac && w === 208)) && (!side || side === w),
              'expected consistent, unmirrored 104pt chain cells');
          });
        } catch (error) {
          throw new Error(name + ': ' + (error.syscall ? error.code : error.message));
        }
        side = image.width;
        const actual = premultiply(image);
        const hint = phase === 'hint' ? rule : null;
        const frames = hint ? rule.poses : [rule.end];
        assert.ok(frames.some(cell => matches(actual, reference(cell, side), side, hint)),
          name + ': expected ' + (hint ? 'pose.base and localized ' + rule.mark : 'chain key frame'));
      }
    }
  }
  assert.equal(files.size, 0, 'unexpected chain files');
}
