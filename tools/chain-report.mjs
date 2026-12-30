// The host supplies only a finished PNG. Compare against the trusted raw
// cells, not another screenshot, filenames alone, or the candidate's assets.
import assert from 'node:assert/strict';
import { lstatSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { doubledBody, premultiply, readCell, reference } from './cell-report.mjs';
import { fields } from './native-pack.mjs';
import { chainArt } from './roam-report.mjs';

export function checkChain(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a chain object');
  const required = {
    api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    pair: true, repeat: true, expiry: true, timing: true, interrupt: true, hover: true,
    rewards: true, reduced: true, mirror: true, hit: true, reunion: true, answers: true, privacy: true,
  };
  fields(actual, required, 'chain.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected chain data');
}

// Permit normal high-quality native resampling outside the 20 pt mark.
// Reject local substitutions as well as diffuse recoloring. On an ending
// there is no exclusion at all, even over the former contact point.
function mismatch(actual, source, side, hint) {
  const scale = side / 104;
  let alpha = 0, error = 0;
  let peak = 0, worst = 0, spill = -1, hole = -1;
  let ink = 0, light = 0, dark = 0, supported = 0, gold = 0, blue = 0;
  let dx = 0, dy = 0, xy = 0, xx = 0, yy = 0;
  const cx = hint ? hint.at[0] * 104 : 0, cy = hint ? hint.at[1] * 104 : 0;
  for (let i = 0; i < actual.length; i += 4) {
    const diff = Math.max(Math.abs(actual[i] - source[i]), Math.abs(actual[i + 1] - source[i + 1]),
      Math.abs(actual[i + 2] - source[i + 2]), Math.abs(actual[i + 3] - source[i + 3]));
    const x = (i / 4 % side + 0.5) / scale - cx;
    const y = (Math.floor(i / 4 / side) + 0.5) / scale - cy;
    if (!hint || Math.abs(x) > 10 || Math.abs(y) > 10) {
      if (diff > peak) { peak = diff; worst = i; }
      if (!source[i + 3] && actual[i + 3] > 16 && spill < 0) spill = i;
      alpha += source[i + 3];
      error += diff;
    } else {
      // Overlay composition cannot punch a hole through the animal.
      if (actual[i + 3] < source[i + 3] - 56 && hole < 0) hole = i;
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
  // Score the full body so a failure identifies the closest candidate
  // pose. Report only local, top-down pixel coordinates and measurements.
  const score = alpha ? error / alpha : Infinity;
  const fail = (reason, i) => {
    const where = i === undefined ? 'anchor=(' + cx.toFixed(3) + ',' + cy.toFixed(3) + ')pt' :
      'pixel=(' + (i / 4 % side) + ',' + Math.floor(i / 4 / side) + ')px' +
      ' actual=[' + actual.subarray(i, i + 4).join() + '] reference=[' + source.subarray(i, i + 4).join() + ']';
    return { score, message: reason + ' ' + where };
  };
  if (peak > 56) return fail('body max delta=' + peak + ' expected <=56', worst);
  if (spill >= 0) return fail('background alpha=' + actual[spill + 3] + ' expected <=16', spill);
  if (!alpha || error > 0.04 * alpha) return fail('body error=' + (100 * score).toFixed(4) + '% expected <=4%', worst);
  if (!hint) return;
  const center = 4 * (Math.floor(cy * scale) * side + Math.floor(cx * scale));
  if (source[center + 3] < 8) return fail('anchor alpha=' + source[center + 3] + ' expected >=8', center);
  if (hole >= 0) return fail('overlay alpha loss=' + (source[hole + 3] - actual[hole + 3]) + ' expected <=56', hole);

  // Area and centroid use points, so both backing scales have the same
  // bounds. The two star-pet hints share one paw. Use the tilt of the
  // feather, gold star, tall drop and wide ripple to reject swapped marks
  // even when pasted at the right anchor on the right pose.
  const area = scale * scale;
  if (ink < 32 * area || ink > 300 * area) return fail('ink=' + ink / area + ' expected 32..300pt²');
  if (supported < 24 * area) return fail('supported=' + supported / area + ' expected >=24pt²');
  if (light < 3 * area || dark < 3 * area) {
    return fail('light=' + light / area + ' dark=' + dark / area + ' expected both >=3pt²');
  }
  const distance = Math.hypot(dx, dy);
  if (distance > 2.5 * ink) return fail('centroid offset=' + (distance / ink).toFixed(4) + ' expected <=2.5pt');
  const tilt = xy / ink - (dx / ink) * (dy / ink);
  const width = xx / ink - (dx / ink) ** 2, height = yy / ink - (dy / ink) ** 2;
  if (hint.mark === 'feather') return tilt < -3 ? undefined : fail('tilt=' + tilt.toFixed(4) + ' expected <-3');
  if (Math.abs(tilt) >= 3) return fail('tilt=' + tilt.toFixed(4) + ' expected abs <3');
  if (hint.mark === 'star') {
    if (gold < 12 * area) return fail('gold=' + gold / area + ' expected >=12pt²');
    if (Math.abs(width - height) >= 4) return fail('variance gap=' + Math.abs(width - height).toFixed(4) + ' expected <4');
    return;
  }
  if (blue < 8 * area) return fail('blue=' + blue / area + ' expected >=8pt²');
  if (hint.mark === 'drop' ? height > width : hint.mark === 'ripple' && width > height) return;
  return fail('variance x=' + width.toFixed(4) + ' y=' + height.toFixed(4) +
    ' expected ' + (hint.mark === 'drop' ? 'y>x' : 'x>y'));
}

export function checkChainImages(directory, mac = true) {
  let files;
  try {
    assert.ok(lstatSync(directory).isDirectory(), 'expected a chain directory without a link');
    files = new Set(readdirSync(directory));
  } catch (error) {
    if (error.syscall) throw new Error('chain directory: ' + error.code);
    throw error;
  }
  let side, backing;
  for (const [prefix, pack] of [['star', 'starmoon'], ['qingya', 'qingya']]) {
    for (const rule of chainArt(pack)) {
      for (const phase of ['hint', 'end']) {
        const name = [prefix, rule.kind, phase].join('-') + '.png';
        assert.ok(files.delete(name), name + ': missing chain image');
        const image = readCell(join(directory, name), name, 'chain', mac, side);
        side = image.width;
        const actual = premultiply(image);
        const hint = phase === 'hint' ? rule : null;
        const frames = hint ? rule.poses : [rule.end];
        const doubled = side === 208 && doubledBody(actual, hint);
        const sprite = doubled ? 104 : side;
        let best;
        const matched = frames.some((cell, index) => {
          const issue = mismatch(actual, reference(cell, side, doubled), side, hint);
          if (!issue) return true;
          if (!best || issue.score < best.score) best = { ...issue, index };
          return false;
        });
        if (!matched) {
          const expected = hint ? 'pose.base and localized ' + rule.mark : 'chain key frame';
          assert.fail(name + ': expected ' + expected + ' sprite=' + sprite + 'px output=' + side +
            'px candidate=' + (best.index + 1) + '/' + frames.length + ' ' + best.message);
        }
        backing ??= sprite;
        assert.equal(sprite, backing, name + ': sprite=' + sprite + 'px expected ' + backing + 'px throughout chain');
      }
    }
  }
  assert.equal(files.size, 0, 'unexpected chain files');
}
