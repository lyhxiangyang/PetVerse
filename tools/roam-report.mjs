import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { lstatSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode, tile } from '../assets/tools/png.mjs';
import { checkBuiltinEvents } from './builtin-events.mjs';
import { bindings, bubbleKeys, chainKeys, fields, ledgeKeys, qingyaId, read, starId } from './native-pack.mjs';

export function checkRoam(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a roam object');
  const required = {
    api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    flight: true, hop: true, stay: true, depart: true, fallback: true,
    stale: true, blocked: true, privacy: true, edges: true, answers: true,
  };
  fields(actual, required, 'roam.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected roam data');
}

export function checkLedge(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a ledge object');
  const required = {
    api: 1, events: 102, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    fish: true, nap: true, nest: true, hide: true, reveal: true, balance: true, point: true,
    jump: true, catch: true, menu: true, stale: true, protected: true, quiet: true, privacy: true,
  };
  fields(actual, required, 'ledge.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected ledge data');
}

// Average premultiplied RGBA over relative areas. This preserves the full
// silhouette, including intentional wall/ceiling contact, across native DPI
// settings. Unseen RGB outside the sprite contributes nothing.
const side = 32;
function thumbnail({ data, width }, mirror = false) {
  const pixels = new Uint8Array(side * side * 4);
  const edge = i => Math.round(i * width / side);
  for (let y = 0; y < side; ++y) {
    for (let x = 0; x < side; ++x) {
      const left = edge(x), right = edge(x + 1), top = edge(y), bottom = edge(y + 1);
      const n = (right - left) * (bottom - top);
      let red = 0, green = 0, blue = 0, alpha = 0;
      for (let row = top; row < bottom; ++row) {
        for (let col = left; col < right; ++col) {
          const src = 4 * (row * width + col), a = data[src + 3];
          red += data[src] * a;
          green += data[src + 1] * a;
          blue += data[src + 2] * a;
          alpha += a;
        }
      }
      const dst = 4 * (y * side + (mirror ? side - 1 - x : x));
      pixels[dst] = Math.round(red / (255 * n));
      pixels[dst + 1] = Math.round(green / (255 * n));
      pixels[dst + 2] = Math.round(blue / (255 * n));
      pixels[dst + 3] = Math.round(alpha / n);
    }
  }
  return pixels;
}

function distance(actual, source, limit) {
  let alpha = 0, silhouette = 0, color = 0;
  for (let i = 0; i < source.length; i += 4) {
    alpha += source[i + 3];
    silhouette += Math.abs(actual[i + 3] - source[i + 3]);
    for (let c = 0; c < 3; ++c) color += Math.abs(actual[i + c] - source[i + c]);
    if (silhouette + color > limit) return Infinity;
  }
  // Allow interpolation and subpixel rounding. Do not count transparent
  // margins as matches, especially on narrow climbing sprites.
  return alpha > 0 && silhouette <= 0.06 * alpha && color <= 3 * 0.075 * alpha ? silhouette + color : Infinity;
}

// Some still poses are close enough to an idle frame to pass both tolerances.
// The closest matching cell must actually belong to the recorded phase.
function closest(image, cells, allowed, natural = false) {
  const actual = thumbnail(image), mirrored = thumbnail(image, true);
  const error = (source, limit) => Math.min(distance(actual, source, limit), distance(mirrored, source, limit));
  let best = Infinity, index;
  for (const i of allowed) {
    const score = natural ? distance(actual, cells[i], best) : error(cells[i], best);
    if (natural && distance(mirrored, cells[i], score) <= score) continue;
    if (score < best) {
      best = score;
      index = i;
    }
  }
  if (index !== undefined && cells.every((cell, i) => allowed.has(i) || error(cell, best) > best)) return index;
}

// Cache the small reference views, never the submitted evidence. The
// preview verifier runs outside the checkout and must not use candidate art.
const references = new Map();
function reference(pack) {
  if (references.has(pack)) return references.get(pack);
  const directory = join(import.meta.dirname, '../assets', pack);
  const m = read(join(directory, 'manifest.json'));
  assert.equal(m.packId, pack === 'starmoon' ? starId : qingyaId, pack + ' identity');
  checkBuiltinEvents(m);
  const { event, autonomy } = bindings(m);
  const bytes = readFileSync(join(directory, 'atlas.png'));
  assert.equal(createHash('sha256').update(bytes).digest('hex'), m.sha256['atlas.png'], pack + ' digest');
  const atlas = decode(bytes);
  assert.deepEqual([atlas.width, atlas.height], [m.cell * m.columns, m.cell * m.rows], pack + ' atlas');
  const cells = Array.from({ length: m.columns * m.rows }, (_, i) => thumbnail(tile(atlas, i, m.cell)));
  const physical = actions => new Set(actions.flatMap(a => a.frames).map(i => m.cellMap?.[i] ?? i));
  const roam = {
    rise: physical([event('roam.fly.up')]), climb: physical([event('edge.climb')]),
    hang: physical([event('edge.hang')]), rest: physical(autonomy),
  };
  const ledge = Object.fromEntries(ledgeKeys.map(key => [key.split('.')[1], physical([event(key)])]));
  // Chains and bubbles need a full-resolution, unflipped reference. Retain only the
  // handful of relevant crops, never the full decoded atlas.
  const crop = i => tile(atlas, m.cellMap?.[i] ?? i, m.cell);
  const base = event('pose.base');
  const poses = [...new Set([...base.frames, base.reduced])].map(crop);
  const chain = chainKeys.map(key => {
    const kind = key.split('.')[1];
    const { at, mark } = m.chains.find(r => (r.from === r.to) === (kind === 'repeat'));
    return { kind, at, mark, poses, end: crop(event(key).reduced) };
  });
  const bubble = bubbleKeys.flatMap(key => event(key).frames.slice(0, 2).map((frame, i) => {
    const expected = new Set([m.cellMap?.[frame] ?? frame]);
    return {
      kind: key.split('.')[1], beat: i + 1, cell: crop(frame),
      nearest: image => closest(image, cells, expected, true) !== undefined,
    };
  }));
  const companion = [...new Set(base.frames)].map((i, index) => ({
    physical: m.cellMap?.[i] ?? i, cell: poses[index],
  }));
  const result = { cells, roam, ledge, chain, bubble, companion };
  references.set(pack, result);
  return result;
}

function checkImages(directory, group) {
  assert.ok(lstatSync(directory).isDirectory(), 'expected a ' + group + ' directory without a link');
  const files = new Set(readdirSync(directory));
  for (const [prefix, pack] of [['star', 'starmoon'], ['qingya', 'qingya']]) {
    const { cells, [group]: phases } = reference(pack);
    const seen = new Set();
    for (const [phase, expected] of Object.entries(phases)) {
      const name = prefix + '-' + phase + '.png', file = join(directory, name);
      const stat = files.delete(name) && lstatSync(file);
      assert.ok(stat && stat.isFile(), name + ': missing regular ' + group + ' image');
      assert.ok(stat.size <= 8 * 1024 * 1024, name + ': oversized ' + group + ' image');
      let image;
      try {
        image = decode(readFileSync(file), false, (w, h) => {
          assert.ok(w === h && w >= 96, 'expected a complete ' + group + ' cell at least 96px wide');
        });
      } catch (error) {
        throw new Error(name + ': ' + error.message, { cause: error });
      }
      const index = closest(image, cells, expected);
      assert.ok(index !== undefined, name + ': expected visible artwork from the corresponding ' + group + ' phase');
      // Hide and reveal share one pose. Re-encoding or flipping that cell
      // cannot demonstrate both phases of the same performance.
      if (group === 'ledge') assert.ok(!seen.has(index), name + ': repeated ledge cell');
      seen.add(index);
    }
  }
  assert.equal(files.size, 0, 'unexpected ' + group + ' files');
}

export const checkRoamImages = directory => checkImages(directory, 'roam');
export const checkLedgeImages = directory => checkImages(directory, 'ledge');
export const chainArt = pack => reference(pack).chain;
export const bubbleArt = pack => reference(pack).bubble;
export const companionArt = pack => reference(pack).companion;
