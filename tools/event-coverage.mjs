// Offline verifier for Rust SINGLE replay. No GUI, tracked output, or
// permission to open installed pet data. Run from any working directory:
//   node tools/event-coverage.mjs atlas
//   node tools/event-coverage.mjs collect <new-directory>
//   node tools/event-coverage.mjs index <existing-rust-jsonl-directory>
//   node tools/event-coverage.mjs verify <directory> [baseline-directory]  (0.17 through 0.13)
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { decode, tile } from '../assets/tools/png.mjs';
import { bindings } from './native-pack.mjs';
import { checkCompanion, verifyPlays } from './companion-coverage.mjs';

const root = fileURLToPath(new URL('..', import.meta.url));
const read = path => readFileSync(join(root, path));
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const header = read('libs/contracts/pet_core.h').toString();
const wire = new Map();
for (const [, key, code] of header.matchAll(/^#define PV_EVT_(\w+)\s+(\d+)u/gm)) {
  if (key === 'NONE') continue;
  const lower = key.toLowerCase();
  const name = lower.startsWith('roam_') ? lower.replaceAll('_', '.') : lower.replace('_', '.');
  assert(!wire.has(+code));
  wire.set(+code, name);
}
assert.equal(wire.size, 102);
assert.equal([...wire.keys()].filter(id => id < 1900).length, 100);
const roam = id => id >= 1601 && id <= 1606;
const ledge = new Set([1701, 1702, 1703, 1704, 1705, 1706, 1711, 1712, 1713, 1714]);
const chain = new Set([1801, 1802]);
const bubble = new Set([1901, 1902]);
assert.deepEqual(new Set([...wire.keys()].filter(id => id >= 1700)), new Set([...ledge, ...chain, ...bubble]));
assert.deepEqual([...chain].map(id => wire.get(id)), ['chain.pair', 'chain.repeat']);
assert.deepEqual([...bubble].map(id => wire.get(id)), ['bubble.lift', 'bubble.pop']);
const lines = JSON.parse(read('libs/pet-core/src/speech/zh-CN.json')).proactive.lines;
const invites = lines.filter(l => l.invite);
assert.equal(lines.length, 36);
assert.equal(invites.length, 16);
const physical = (m, logical) => m.cellMap ? m.cellMap[logical] : logical;
// JSONL keeps the raw ABI flip. Compare semantic directions in the index.
const facing = (m, flip) => flip ^ Number(m.facing === 'left');
const transition = 0x800;
const packs = ['starmoon', 'qingya'];

// Pins the provenance of the Rust test's assertion about distinct, visible
// physical cells. Re-check every pixel, including unused tail padding.
function atlas(pack) {
  const dir = 'assets/' + pack + '/';
  const raw = read(dir + 'manifest.json');
  const m = JSON.parse(raw);
  assert.equal(m.schema, 7);
  assert.equal(m.cell, 256);
  assert(['right', 'left'].includes(m.facing));
  assert.deepEqual([m.version, m.columns, m.rows, m.actions.length], pack === 'starmoon'
    ? ['0.14.0', 16, 16, 86] : ['1.6.0', 14, 16, 97]);
  assert.equal(Object.keys(m.events).length, 104);
  assert.deepEqual(m.defaults, {});
  const png = read(dir + 'atlas.png');
  assert.equal(sha(png), m.sha256['atlas.png']);
  assert.equal(sha(read(dir + 'portrait.png')), m.sha256['portrait.png']);
  const image = decode(png);
  assert.deepEqual([image.width, image.height], [m.columns * m.cell, m.rows * m.cell]);
  const distinct = new Set();
  const original = createHash('sha256');
  const v14 = createHash('sha256');
  const count = pack === 'starmoon' ? 256 : 220;
  assert.equal(sha(raw), pack === 'starmoon'
    ? 'a4b8c6afb8da54dee33b2401c50eb6f7847e5bcae03216de0c285bf3e0978677'
    : '54ec92f5d02b6ed077aa0991de068b9301280a6b2397f1e3b99fd41f4e2276a2');
  for (let i = 0; i < m.rows * m.columns; i++) {
    const pixels = tile(image, i).data;
    if (i < (pack === 'starmoon' ? 253 : 202)) original.update(pixels);
    if (i < (pack === 'starmoon' ? 255 : 214)) v14.update(pixels);
    const flipped = Buffer.alloc(pixels.length);
    let visible = 0;
    for (let p = 0; p < pixels.length; p += 4) {
      if (pixels[p + 3]) visible++;
      else pixels.writeUInt32LE(0, p);
      // Invert only the eight column bits of the RGBA byte address.
      flipped.writeUInt32LE(pixels.readUInt32LE(p), p ^ 0x3fc);
    }
    if (i >= count) {
      assert.equal(visible, 0);
      continue;
    }
    assert(visible > 0, 'empty cell ' + i);
    const key = [sha(pixels), sha(flipped)].sort()[0];
    assert(!distinct.has(key), 'identical or reflected cell ' + i);
    distinct.add(key);
  }
  // SHA-256 over the ordered physical cells of f85a8bd, including RGB
  // under zero alpha. This survives the 11 to 16 column repack.
  assert.equal(original.digest('hex'), pack === 'starmoon'
    ? '0fcc6b65ce7184f1948675da39ffff65c40ede28c1d300cf2729e5158303ce06'
    : '052bacdbbcf609e6331067fe43666d334b73ad0f16dea347c1eac799e83d4437');
  // All 0.14 cells in 672f5bb, including the two chain endings.
  assert.equal(v14.digest('hex'), pack === 'starmoon'
    ? '9d26c21c9a45b4e7ba48a4668224b0f613bcec4fa879feadd48e3ab8d8501a1b'
    : '352d4af6d3d9dac4262bc3f5a25c778e6d0b0bdd5ecfc64fb17a04892965a9d1');
  const offset = (c, x, y) => ((Math.floor(c / m.columns) * 256 + y) * image.width + c % m.columns * 256 + x) * 4;
  const alpha = (c, x, y) => image.data[offset(c, x, y) + 3];
  const cache = new Map();
  // Sample actual source pixels at the requested logical size. Count
  // visually changed pixels on *both* black and white backgrounds. Also
  // compare a reflection so a facing change cannot earn a second image.
  function change(size, a, b) {
    const key = [size, a, b].join('/');
    if (cache.has(key)) return cache.get(key);
    const data = image.data;
    const point = x => Math.floor((x + 0.5) * 256 / size);
    function compare(mirror) {
      let changed = 0;
      let inkA = 0, inkB = 0;
      for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
        const i = offset(a, point(x), point(y));
        const j = offset(b, point(mirror ? size - 1 - x : x), point(y));
        const aa = data[i + 3], ab = data[j + 3];
        if (aa) inkA++;
        if (ab) inkB++;
        let black = 0, white = 0;
        for (let k = 0; k < 3; k++) {
          const d = (data[i + k] * aa - data[j + k] * ab) / 255;
          black = Math.max(black, Math.abs(d));
          white = Math.max(white, Math.abs(d - aa + ab));
        }
        if (Math.min(black, white) >= 12) changed++;
      }
      assert(inkA && inkB, 'empty at ' + size + ' in ' + a + '/' + b);
      return changed;
    }
    const result = Math.min(compare(false), compare(true));
    cache.set(key, result);
    return result;
  }
  for (const action of m.actions) {
    for (const t of action.frames) assert(physical(m, t) < count, 'blank or missing logical tile ' + t);
  }
  const endings = m.actions.slice(-2);
  for (const [i, action] of endings.entries()) {
    const name = wire.get(1901 + i);
    assert.equal(action.id, name);
    assert.equal(m.events[name], name);
    assert.deepEqual(Object.keys(action).sort(), ['frames', 'id', 'ms', 'reduced']);
    assert(action.frames.length >= 2 && action.frames.includes(action.reduced));
    assert(action.ms[0] >= 80 && action.ms[1] >= 80);
    const duration = ends(action).at(-1);
    assert(duration >= 300 && duration <= 1800);
    const [a, b] = action.frames.map(t => physical(m, t));
    assert.notEqual(a, b);
    for (const size of [96, 104]) assert(change(size, a, b) > 0, name + ' first pair');
  }
  for (const size of [96, 104]) for (const key of ['reduced', 0, 1]) {
    const [a, b] = endings.map(e => physical(m, key === 'reduced' ? e.reduced : e.frames[key]));
    assert(change(size, a, b) > 0, 'indistinguishable bubble outcomes');
  }
  for (const [i, event] of [...ledge].entries()) {
    const name = wire.get(event);
    const action = m.actions[(pack === 'starmoon' ? 70 : 82) + i];
    assert.equal(m.events[name], name);
    assert.equal(action.id, name);
    assert.equal(action.mirror ?? 'follow', 'follow');
    assert(!action.zones && !action.loop);
    const [a, b] = action.frames.map(t => physical(m, t));
    assert.notEqual(a, b);
    assert(action.ms[0] >= 40 && action.ms[0] <= 100 && action.ms[1] >= 40);
    for (const size of [96, 104]) assert(change(size, a, b) > 0, name + ' first pair');
  }
  // Independently crop, reflect and sample the decoded image. The caller
  // must match the actual RGBA digest, even on a repeated physical tile.
  const rendered = new Map();
  function raster(size, cell, flip) {
    const key = [size, cell, flip].join('/');
    if (!rendered.has(key)) {
      assert([0, 1].includes(flip) && Number.isInteger(cell) && cell >= 0 && cell < count);
      const pixels = Buffer.alloc(size * size * 4);
      const point = i => Math.floor((i + 0.5) * m.cell / size);
      for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
        const src = offset(cell, point(x), point(y));
        const dst = (size * y + (flip ? size - 1 - x : x)) * 4;
        pixels.writeUInt32LE(image.data.readUInt32LE(src), dst);
      }
      rendered.set(key, { sha: sha(pixels), pixels });
    }
    return rendered.get(key);
  }
  const book = { core: '0.18.0', pack, m, count, manifest: sha(raw), alpha, change, raster };
  const { variants } = bindings(m);
  for (const [event, codes] of pack === 'starmoon' ? [[1202, [10]], [1208, [25]]]
    : [[1202, [30, 27]], [1208, [8, 32]]]) {
    const actions = variants(wire.get(event));
    assert.deepEqual(actions.map(a => m.actions.indexOf(a) + 1), codes);
    for (const a of actions) for (const size of [96, 104]) {
      for (const [i, t] of a.frames.entries()) if (i) {
        assert(change(size, physical(m, t), physical(m, a.frames[i - 1])) > 0, a.id + ' beat ' + i);
      }
    }
  }
  if (pack === 'qingya') {
    for (const [code, fps, ms, beat] of [[27, 50, 2300, 100], [32, 24, 2480, 230]]) {
      const a = m.actions[code - 1];
      assert.deepEqual(a.autoJoin, { limit: 4, fps });
      assert.deepEqual([a.ms[0], ends(a).at(-1), a.pose], [beat, ms, 'front']);
    }
  }
  checkAnchors(book);
  console.log(pack, sha(png), count, 'visible unique cells');
  return book;
}

function binding(m, row) {
  const { name, event, param } = row;
  if (event === 1018) {
    const item = m.manual[param.menu - 1];
    assert.equal(param.label, item.name);
    return [item.clip];
  }
  const value = m.events[event === 1014 ? name + '.' + param.part : name];
  assert(value, 'missing direct binding ' + name);
  if (Array.isArray(value)) return value;
  return [value.reaction ? m.reactions[value.reaction].clip : value];
}

function matches({ rect, closed = [true, true, false, false] }, x, y, flip = false) {
  return rect.every((edge, i) => {
    const coord = i % 2 ? y : x;
    // Reflect the authored boundary. Reflecting a displayed press again
    // can move the exact closed edge 0.3 one ULP out of its rectangle.
    const reverse = flip && i % 2 === 0;
    const bound = reverse ? 1 - edge : edge;
    if (bound === coord) return closed[i];
    return (i < 2) !== reverse ? coord > bound : coord < bound;
  });
}

// Coordinates are already in display space. Test the first matching
// rectangle and require ink at the actual scaled hit.
function hit(book, size, f, [u, v], part) {
  const { m } = book;
  assert(u > 0 && u < 1 && v > 0 && v < 1);
  const source = f.left ? 1 - u : u;
  const zone = Object.keys(m.zones).sort()[f.zones - 1];
  assert(zone && zone === m.actions[f.clip].zones);
  const rect = m.zones[zone].findIndex(r => matches(r, u, v, f.left === 1));
  assert(rect >= 0 && m.zones[zone][rect].part === part, 'wrong first matching part');
  assert(book.alpha(f.physical, Math.floor(source * 256), Math.floor(v * 256)) > 240);
  const { pixels } = book.raster(size, f.physical, f.left);
  assert(pixels[4 * (Math.floor(v * size) * size + Math.floor(u * size)) + 3] > 240);
  return { zone, rect, part };
}

function checkAnchors(book) {
  const { m } = book;
  const clip = m.actions.findIndex(a => a.id === m.events['pose.base']);
  const base = m.actions[clip];
  const zones = Object.keys(m.zones).sort().indexOf(base.zones) + 1;
  assert.equal(m.chains.length, 2);
  for (const [i, { from, to, at: [x, v] }] of m.chains.entries()) {
    const action = m.actions.find(a => a.id === m.events[wire.get(1801 + i)]);
    assert.equal(from === to, i === 1);
    assert(!action.zones && !action.loop && !action.autoJoin && !action.manualJoin);
    assert.equal(action.mirror ?? 'follow', 'follow');
    const duration = action.ms.reduce((a, b) => a + b);
    assert(duration >= 550 && duration <= 1800);
    assert(action.ms[0] >= 60 && action.ms[0] <= 180 && action.ms[1] >= 80);
    const [a, b] = action.frames.map(t => physical(m, t));
    for (const size of [96, 104]) {
      assert(book.change(size, a, b) > 0);
      assert(book.change(size, physical(m, base.reduced), physical(m, action.reduced)) > 0);
      for (const left of [0, 1]) for (const t of [...base.frames, base.reduced]) {
        const u = left ? 1 - x : x;
        assert(Math.min(u, 1 - u, v, 1 - v) * size >= 10);
        hit(book, size, { clip, left, zones, physical: physical(m, t) }, [u, v], to);
      }
    }
  }
}

function touch(book, trial, row) {
  const { m } = book;
  const input = trial.inputs.findLast(i => i.at <= row.start && ['probe_commit', 'pat_intent'].includes(i.op));
  assert(input);
  if (input.op === 'pat_intent') {
    assert.equal(row.event, 1013);
    return;
  }
  const p = input.data;
  assert.equal(p.reused, -7);
  assert.equal(p.left, row.frames[0].left);
  assert.equal(p.flags & transition, 0);
  assert(m.actions[p.index].frames.includes(p.tile));
  assert.equal(p.physical, physical(m, p.tile));
  assert(p.point.every(v => Number.isInteger(v) && v >= 0 && v < 256));
  const [px, y] = p.point;
  const x = p.left ? 255 - px : px;
  assert(book.alpha(p.physical, x, y) > 240, 'non-solid press');
  if (row.event === 1017) {
    assert(p.flags & 0x200);
    assert.equal(p.zones, 0);
    return;
  }
  const zone = Object.keys(m.zones).sort()[p.zones - 1];
  assert.equal(m.actions[p.index].zones, zone);
  const index = m.zones[zone].findIndex(r => matches(r, (x + 0.5) / 256, (y + 0.5) / 256));
  if (row.event === 1013) assert.equal(index, -1);
  else {
    assert.equal(zone, row.param.zone);
    assert.equal(index, row.param.rect);
    assert.equal(m.zones[zone][index].part, row.param.part);
  }
}

function invitation(trial, row) {
  const { line, days, mind } = row.param;
  const source = lines[line - 1];
  assert.equal(source.invite.event, row.name);
  assert.equal(trial.scene, source.id);
  assert.equal(days, 366);
  assert(days >= source.minDay);
  if (source.mind) assert.equal(mind, source.mind === 'play' ? 1 : 0);
  assert.equal(trial.inputs.find(i => i.op === 'proactive_set').data, 3);
  const pulses = trial.inputs.filter(i => i.op === 'proactive');
  const active = pulses.filter(i => i.data.idle === 1);
  assert.equal(active.length, line === 35 ? 46 : 0);
  for (let i = 0; i < active.length; i++) {
    assert.equal(active[i].data.op, 2);
    assert.equal(active[i].at - pulses[0].at, 180000 + 60000 * i);
  }
  const round = pulses.slice(-5);
  assert.equal(pulses.length, 6 + active.length);
  assert.deepEqual(round.map(({ data: d }) => [d.op, d.phase, d.line, d.idle, d.flags, d.ticket_changed]), [
    [2, 1, line, 2, 1, true], [3, 2, line, 2, 1, false], [4, 3, line, 0, 3, false],
    [6, 4, line, 0, 7, true], [8, 0, 0, 0, 7, true]
  ]);
  assert.equal(round[0].at - pulses[0].at, 180000 + 60000 * active.length);
  assert.equal(round[3].at, row.start);
  assert.equal(round[4].at - row.start, 6000);
  assert.equal(round[3].data.remaining, 6000);
  assert(row.end - row.start <= 2000);
  assert(trial.inputs.some(i => i.op === 'stale_yes' && i.data === -7));
}

// Check rendered samples against the first two *specific* physical cells,
// the clip timeline and the actual flip. A stitched or late fragment fails.
function verifyLedgeFrames(m, { trial, clock }, row, cells) {
  const { event, frames, start, end, param } = row;
  const action = m.actions[row.index];
  const beats = action.ms;
  const slack = clock === 'next' ? 0 : 16;
  const contact = event === 1714 ? trial.rows.find(r => r.event === 1713).start + 490 : start;
  assert(start >= contact && start <= contact + slack);
  assert.equal(Boolean(facing(m, frames[0].left)), param.left);
  assert.deepEqual(cells, row.pair);
  assert.deepEqual(cells, action.frames.slice(0, 2).map(t => physical(m, t)));
  const duration = event === 1713 ? 490 : beats.reduce((a, b) => a + b);
  assert(end >= contact + duration && end <= contact + duration + slack);
  // These fixtures split an interval only at the ordinary support timer
  // or when stopping at the end of the 350 ms landing. A shorter interval
  // with the same pixels could otherwise pass as an extra display tick.
  const samples = trial.inputs.filter(i => i.op === 'ledge' && i.data.op === 5);
  for (const f of frames) {
    assert.equal(f.zones, 0);
    assert.equal(f.flags & 0x500008, event === 1713 ? 0x400008 : 0);
    assert.equal(f.support, event === 1713 || event === 1706 ? 'none' : event === 1714 ? 'B' : 'A');
    if (event !== 1713) assert.deepEqual([f.x, f.y], [frames[0].x, frames[0].y]);
    let age = f.at - contact, i = 0;
    while (i + 1 < beats.length && age >= beats[i]) age -= beats[i++];
    assert.equal(f.tile, action.frames[i], 'clip beat at ' + f.at);
    const phase = f.at % 50;
    const tick = (phase < 16 ? 16 : phase < 33 ? 33 : 50) - phase;
    const delay = clock === '60hz' ? tick : f.next_ms;
    const nextSample = samples.find(i => i.at > f.at)?.at ?? Infinity;
    const stop = event === 1714 ? contact + 350 : Infinity;
    assert.equal(f.ms, Math.min(delay, nextSample - f.at, stop - f.at), 'unscheduled frame interval');
  }
}

const near = (a, b) => assert(Math.abs(a - b) < 1e-7, a + ' != ' + b);
const wide = ['A', 100, 360, 900, 600];

function verifySides({ trial, size }, sample, settled, left) {
  const both = trial.scene === 'balance';
  const rows = trial.rows.slice(1);
  const body = size * 5 / 6;
  assert.deepEqual(rows.map(r => r.event), both ? [1703] : [1701, 1702]);
  assert.equal(sample.length, 16);
  for (const { at, data } of sample) {
    const dt = at - settled;
    const tight = dt >= 600 && dt < 1800;
    const front = ['B', 0, 300, (left ? tight : both) ? 500 - 0.65 * body : 300, 600];
    const base = [...wide];
    if (left ? both : tight) base[3] = 500 + 0.65 * body;
    assert.deepEqual(data.windows, [front, base], 'front blocker / right edge');
    near(data.x + size / 2, 500);
  }
  // Each confirmation requires two full 200 ms intervals. A step or
  // repeated sample at the same instant cannot close the 300 ms gate.
  for (const row of rows) {
    assert.equal(row.start, settled + (row.event === 1702 ? 2200 : 1000));
    assert.equal(sample.find(i => i.at === row.start).data.event, row.event);
  }
  assert.notEqual(rows[0].frames[0].left, trial.rows[0].frames[0].left);
}

function verifyStay({ trial, size, clock }, calls, sample, settled, left) {
  const { scene, fixture, inputs } = trial;
  const auto = scene === 'fly' || scene === 'hop';
  const corner = scene === 'nest';
  const row = trial.rows.at(-1);
  const { param, start, life, frames } = row;
  const origin = inputs.find(i => i.op === 'settled');
  const finish = inputs.find(i => i.op === 'visit_end');
  const slack = clock === 'next' ? 0 : 16;
  assert(origin && finish);
  assert.deepEqual([origin.at, param.settled, finish.at], [settled, settled, settled + 18000]);
  assert.equal(origin.data.quiet, auto ? 0 : 300000);
  assert.equal(life.quiet_ms, auto ? 0 : 300000 - (start - settled));
  assert.equal(finish.data.quiet, auto ? 0 : 282000);
  const gate = 7000 + 15 * (100 - life.curiosity) + 5 * (100 - life.activity);
  assert.equal(param.gate, gate);
  assert(start >= settled + gate - slack && start <= settled + 16000);
  const acts = finish.data.events;
  assert(acts.some(([t, e]) => e >= 1201 && e <= 1209 && Math.abs(t - settled - 3000) <= slack));
  assert.deepEqual(acts.filter(([,e]) => ledge.has(e)), [[start, row.event]]);
  const show = acts.findIndex(([t]) => t === start);
  const [end, pose] = acts[show + 1];
  assert.equal(end, row.end);
  assert.equal(pose, acts[show - 1][1]);
  assert(pose >= 1000 && pose <= 1002);
  const resumed = acts[show + 2][0] - end;
  if (auto || corner) assert.equal(resumed, 2000);
  else assert(resumed > 2000);
  if (corner) {
    assert.equal(row.event, 1706);
    assert.equal(frames[0].x, left ? 1000 - size - 5 : 5);
    assert.equal(frames[0].y, 720 - size);
    assert(!inputs.some(i => i.op === 'windows'));
    assert.deepEqual(calls.map(i => i.data.op), [2, 10]);
    const verify = calls.at(-1);
    assert.deepEqual([verify.at, verify.data.from, verify.data.phase, verify.data.windows], [start, 5, 0, []]);
    return;
  }
  const target = auto ? inputs.find(i => i.op === 'roam_scene' && i.data.op === 3).data.windows[0] : wide;
  const middle = (target[1] + target[3]) / 2;
  assert(target[3] - target[1] >= 1.6 * (size * 5 / 6));
  assert.equal(left, frames[0].x + size / 2 > middle);
  assert.equal(row.event, scene === 'nap' ? 1705 : 1704);
  assert.equal(sample.find(i => i.at === start)?.data.event, row.event);
  for (const { data } of sample) assert.deepEqual(data.windows, [target]);
  assert.equal(sample.filter(i => i.at < finish.at).length, 92);
  if (auto) {
    const away = inputs.find(i => i.op === 'departure');
    assert(away && away.at >= settled + 35000 && away.at <= settled + 85000);
    assert.equal(away.data.support, 'none');
    assert.equal(away.data.flags & 0x500008, 8);
  } else {
    assert.equal(sample.length, 92);
    const reopen = inputs.find(i => i.op === 'reopen');
    assert(reopen && reopen.at === finish.at);
    assert.equal(reopen.data.quiet, finish.data.quiet);
    assert.equal(calls.at(-1).data.op, 2);
  }
  if (scene === 'nap') {
    const history = inputs.find(i => i.op === 'activity');
    assert(history && history.data.events.some(([,e]) => e === 1004));
    assert.deepEqual([fixture.seed, history.at, history.data.mind], [20, 116000, 2]);
    assert(history.data.energy <= 24 && life.energy <= 55 && life.mind === 2);
  } else {
    assert(life.energy >= 75 && life.mind !== 2);
    if (!auto) {
      assert.equal(fixture.seed, 4);
      const sync = inputs.filter(i => i.op === 'life_sync' && i.at === 0);
      assert.deepEqual(sync.map(i => i.data[1]), [0, 1, 0]);
      assert.equal(sync[2].data[0] - sync[1].data[0], 1500000);
      assert.equal(origin.data.energy, 83);
    }
  }
}

function verifyCross({ trial, size, clock }, calls, settled, left) {
  const [, point, ready, air, land] = trial.rows;
  const bank = (id, x) => [id, x, 174, x + 200, 600];
  const rows = [bank('A', left ? 700 : 100), bank('B', left ? 468 : 332)];
  assert.deepEqual(trial.rows.map(r => r.event), [1116, 1711, 1712, 1713, 1714]);
  for (const i of calls.slice(1)) assert.deepEqual(i.data.windows, rows);
  assert.equal(point.start, settled + 1000);
  assert(point.end <= ready.start);
  const actions = calls.filter(i => i.data.op >= 7 && i.data.op <= 10);
  assert.deepEqual(actions.map(({data:d}) => [d.op, d.from, d.phase]), [
    [7, 0, 1], [left ? 8 : 9, 1, 2], [10, 3, 4]
  ]);
  const [open, pick, verify] = actions;
  assert.equal(open.data.directions, left ? 1 : 2);
  assert.deepEqual([open.at, pick.at, ready.start], Array(3).fill(settled + 1800));
  const menu = trial.inputs.filter(i => i.at === open.at);
  assert.deepEqual(menu.map(i => [i.op, i.data.op ?? i.data]), [
    ['roam_scene', 2], ['play_reset', 0], ['ledge', 7], ['ledge', left ? 8 : 9], ['roam_scene', 1]
  ]);
  assert.equal(verify.at, air.start);
  assert.equal(ready.end, air.start);
  assert.equal(verify.data.contact_ms, 490);
  const body = size * 5 / 6;
  const from = left ? 752 : 248;
  const to = left ? rows[1][3] - 0.59 * body : rows[1][1] + 0.59 * body;
  near(ready.frames[0].x + size / 2, from);
  near(land.frames[0].x + size / 2, to);
  assert.equal(air.end, land.start);
  const end = trial.inputs.find(i => i.op === 'landed');
  assert(end);
  assert.deepEqual([end.at, end.data.quiet, end.data.support], [air.start + 490 + 350, 300000, 'B']);
  assert.equal(land.end, end.at);
  // Analytic equal-height arc. Reconstruct every sample-before-step request
  // from the recorded positive intervals, including the last contact step.
  const refresh = [];
  let fresh = air.start;
  for (const f of air.frames) {
    const t = (f.at - air.start) / 1000;
    near(f.x + size / 2, from + (to - from) * t / (Math.sqrt(24) / 10));
    near(f.y, ready.frames[0].y + body * (10 * t * t - Math.sqrt(24) * t));
    assert(f.next_ms <= 16);
    const contact = air.start + 490 - f.at;
    if (f.at + f.ms - fresh >= 80 || (contact > 0 && f.ms >= contact)) {
      refresh.push([f.at, 4, 4, contact]);
      fresh = f.at;
    }
  }
  assert.deepEqual(calls.filter(i => i.data.op === 11).map(({at, data:d}) =>
    [at, d.from, d.phase, d.contact_ms]), refresh);
  assert(Math.abs(air.end - air.start - 490) <= (clock === 'next' ? 0 : 16));
}

// One trial per causal chain. A row with the right clip but the wrong
// inputs, support geometry, visit, or menu state is not evidence.
function verifyTrace(m, record) {
  const { trial, size } = record;
  const { scene, inputs, rows } = trial;
  const claims = rows.filter(r => ledge.has(r.event));
  const calls = inputs.filter(i => i.op === 'ledge');
  if (!claims.length && !calls.length) return;
  assert(claims.length && calls.length);
  const left = claims[0].param.left;
  const auto = scene === 'fly' || scene === 'hop';
  const corner = scene === 'nest';
  const jump = scene === 'cross';
  const landing = rows.find(r => r.event === (auto ? 1117 : corner ? 1121 : 1116));
  assert(landing);
  const settled = landing.start + 350;
  const foot = size * m.baseline / m.cell;
  const top = landing.frames[0].y + foot;
  assert.equal(calls[0].data.op, 2);
  assert(calls[0].at <= landing.start);
  assert(inputs.some(i => i.op === 'roam_scene' && i.data.op === 1 && i.at <= landing.start));
  if (!auto) {
    const release = inputs.findLast(i => i.op === 'release_2d');
    assert(release);
    assert.deepEqual([release.at, release.data], [landing.start, [0, 0]]);
    const lastDrag = inputs.findLast(i => i.op === 'drag');
    assert(lastDrag);
    assert.deepEqual(lastDrag.data, [landing.frames[0].x, landing.frames[0].y + (corner ? 0 : 3)]);
    if (!corner) {
      const placed = inputs.find(i => i.op === 'windows');
      assert(placed && placed.at < release.at);
      assert.deepEqual(placed.data, calls.find(i => i.data.op === 5)?.data.windows);
    }
  }
  for (const row of claims) {
    assert.equal(row.param.left, left);
    if (row.event !== 1713) near(row.frames[0].y + foot, top);
    if (!auto && ![1713, 1714].includes(row.event)) near(row.frames[0].x, landing.frames[0].x);
    if (row.event !== 1714) {
      const trigger = calls.find(i => i.at === row.start && i.data.event === row.event);
      assert(trigger, 'no fresh trigger for ' + row.name);
      assert.equal(trigger.data.support, row.frames[0].support);
    }
  }
  for (const {at, data: d} of calls) {
    assert.equal(d.rc, 0);
    assert.equal(d.ticket, d.op >= 8);
    assert.equal(d.changed, d.op >= 7 && d.op <= 10);
    assert([2,5,7,8,9,10,11].includes(d.op));
    if (d.op === 2) assert.deepEqual([d.phase, d.windows], [0, []]);
    if (!jump) assert([2,5].includes(d.op) || corner && d.op === 10);
    if (d.op === 5 || d.op === 11) {
      const active = claims.find(r => r.start <= at && at < r.end);
      if (!active) assert(!ledge.has(d.event));
      else {
        const frame = active.frames.find(f => f.at === at);
        assert(frame, 'missing post-sample frame');
        assert.deepEqual([d.event, d.support, d.x, d.y, d.flags],
          [active.event, frame.support, frame.x, frame.y, frame.flags]);
      }
    }
  }
  const sample = calls.filter(i => i.data.op === 5);
  for (const [n, {at, data:d}] of sample.entries()) {
    const onTarget = jump && at >= rows.at(-1).start;
    // OPEN/PICK take the place of the next regular sample at +1800.
    const expectedAt = onTarget ? rows.at(-1).start + 200 * (n - 13)
      : jump && n >= 11 ? rows[2].start + 200 * (n - 10)
      : landing.start + (n < 2 ? 200 * n : 350 + 200 * (n - 2));
    assert.equal(at, expectedAt, 'support sample time');
    if (d.support === 'none') {
      assert(auto && n === sample.length - 1 && d.flags & 8);
      continue;
    }
    assert.equal(d.support, onTarget ? 'B' : 'A');
    const bank = d.windows.find(w => w[0] === d.support);
    assert(bank);
    near(d.y + foot, bank[2]);
    near(bank[2], top);
    assert(d.x + size / 12 >= bank[1] && d.x + 11 * size / 12 <= bank[3]);
    if (!auto && !onTarget) near(d.x, landing.frames[0].x);
  }
  if (jump) {
    assert.equal(sample.length, 15);
    verifyCross(record, calls, settled, left);
  } else if (scene === 'side' || scene === 'balance') {
    verifySides(record, sample, settled, left);
  } else {
    assert(auto || corner || scene === 'fish' || scene === 'nap');
    assert.equal(claims.length, 1);
    verifyStay(record, calls, sample, settled, left);
  }
}

// The independent clock starts at the actual public call, never at a
// convenient second frame. Include repeated beats and the last interval.
const utc = 1704099600000;
const day = 86400000;
const isAnswer = e => e >= 1401 && e <= 1412;
const isReturn = e => e === 1019 || e === 1020;
const inputs = (trial, op) => trial.inputs.filter(i => i.op === op);
function one(trial, op) {
  const found = inputs(trial, op);
  assert.equal(found.length, 1, trial.scene + ' ' + op);
  return found[0];
}

function tick(at) {
  const phase = at % 50;
  return (phase < 16 ? 16 : phase < 33 ? 33 : 50) - phase;
}

function ends(action) {
  let ms = 0;
  return action.frames.map((_, i) => action.ms ? (ms += action.ms[i]) : Math.ceil((i + 1) * 1000 / action.fps));
}

function show(record, row, action, mode) {
  const { clock } = record;
  const { start, end, frames, event } = row;
  const beats = ends(action);
  const duration = beats.at(-1);
  const outcome = bubble.has(event);
  const cap = outcome ? duration : isReturn(event) ? 2200 : event === 1014 ? Infinity : event === 1018 ? 3000 : 2000;
  assert(!action.loop && duration <= cap);
  assert(end >= start + duration && end <= start + duration + (clock === 'next' ? 0 : 16));
  if (outcome) assert.equal(end, start + duration);
  for (const f of frames) {
    const age = f.at - start;
    const i = beats.findIndex(b => b > age);
    assert(i >= 0);
    assert.equal(f.tile, mode === 9 ? action.reduced : action.frames[i], 'beat at ' + age);
    const still = outcome ? duration - age : Math.min(250, duration - age);
    assert.equal(f.next_ms, mode === 9 ? still : beats[i] - age);
    assert.equal(f.ms, Math.min(cap - age, clock === 'next' ? f.next_ms : tick(f.at)));
    assert.equal(f.support, 'none');
    assert.equal(f.x, frames[0].x);
    assert.equal(f.y, frames[0].y);
    if (chain.has(event) || isReturn(event) || outcome) assert.equal(f.zones, 0);
    if (outcome) assert.equal(f.flags, 0x7c0c1, 'idle, tappable, unblocked base under cue');
  }
}

// B35 alone needs unrestricted travel before the final sit. Its rightward
// fixtures preserve the topic while accounting for the two work-area widths.
const invitationSeeds = new Map([
  [7,[19,11]], [8,[19,18]], [9,[4,5]], [11,[19,64]], [19,[4,1]], [20,[4,14]],
  [21,[4,26]], [22,[4,6]], [23,[19,0]], [25,[4,21]], [26,[4,57]], [27,[4,2]],
  [28,[4,132]], [29,[19,1]], [30,[4,27]], [35,[11,8]]
]);

function answer(record, row, left, mode) {
  const { size, trial } = record;
  const n = row.param.line;
  assert(invitationSeeds.has(n));
  const [seed, shift] = n === 35 && !left ? (size === 96 ? [1, 14] : [18, -1]) : invitationSeeds.get(n);
  const open = utc + shift * day;
  assert.deepEqual(trial.fixture, { seed, open, adopt: open - 365 * day });
  assert.equal(trial.rows.length, 1);
  assert.equal(trial.scene, 'B' + String(n).padStart(2, '0'));
  assert.equal(lines[n - 1].id, trial.scene);
  assert.deepEqual([row.life.mind, row.life.days, row.life.quiet_ms], [row.param.mind, row.param.days, 0]);
  // Waiting 500 ms can complete one 2 s rest credit while autonomous.
  assert(row.life.energy <= 100 && row.life.energy >= row.param.energy &&
    row.life.energy - row.param.energy <= Number(mode === 0));
  const env = inputs(trial, 'proactive');
  assert.deepEqual([env[0].at, env[0].data.op, env[0].data.next_ms], [121848, 1, 180000]);
  assert(env.every(i => i.data.gate === 2));
  const [prepared, verified, shown, accepted] = env.slice(-5);
  assert.deepEqual([verified.at, shown.at, shown.data.remaining, accepted.at - shown.at],
    [prepared.at, prepared.at, 15000, 500]);
  assert.deepEqual(one(trial, 'chain_enable'), { op: 'chain_enable', at: prepared.at - 1000, data: 1 });
  assert.deepEqual(inputs(trial, 'command').filter(i => i.at).map(i => i.data), mode === 9 ? [9, 3] : [3]);
  assert.equal(one(trial, 'stale_yes').at, row.start);
  invitation(trial, row);
}

function reunion({ trial }, row) {
  const mind = row.event - 1019;
  const seed = mind ? 4 : 1;
  assert.equal(trial.scene, 'return-' + seed);
  assert.deepEqual(trial.fixture, { seed, open: utc, adopt: utc });
  assert.equal(trial.rows.length, 1);
  assert.deepEqual([row.life.flags, row.life.mind, row.start], [2, mind, 1598]);
  assert.deepEqual(one(trial, 'chain_enable'), { op: 'chain_enable', at: 848, data: 1 });
  assert.deepEqual(one(trial, 'reunion'), { op: 'reunion', at: row.start, data: [mind, 1, 2] });
  for (const [t, reduced, away] of [[trial, 0, 1800000], [trial.reduced, 1, 1800000], [trial.short, 0, 1799999]]) {
    assert(t && t.scene === trial.scene);
    assert.deepEqual(t.fixture, trial.fixture);
    assert.deepEqual(t.inputs.slice(0, trial.inputs.length - 3), trial.inputs.slice(0, -3));
    assert.deepEqual(inputs(t, 'command').filter(i => i.at).map(i => i.data), reduced ? [9] : []);
    assert.deepEqual(inputs(t, 'life_sync').map(i => [i.at, ...i.data]),
      [[0, utc, 0], [848, utc + 848, 1], [848, utc + 848 + away, 0]]);
    if (t === trial) continue;
    assert.deepEqual(t.rows, []);
    const { at, data } = one(t, 'no_reunion');
    assert.deepEqual([at, data.reduced, data.flags], [3798, reduced, 0]);
    assert(data.events[0] === 1000 && !data.events.some(isReturn));
    if (reduced) assert.deepEqual(data.events, [1000]);
  }
}

// Read the chain transcript as an ordered exchange. A second click can
// never substitute a token, a new base frame or a different contact.
const controls = ['6000', '6001', 'dismiss', 'cancel', 'reset', 'unshown', '4999', '5000'];
const sourcePoint = { wing: [65,156], paw: [95,223], umbrella: [75,184], boots: [127.5,227.5] };
const blocked = 0x3320;

function chainTrace(book, { size, clock }, trial, event, left, mode, control = '') {
  const { m } = book;
  const rule = m.chains[event - 1801];
  const flip = left ^ Number(m.facing === 'left');
  const orient = ([x, y]) => [flip ? 1 - x : x, y];
  const at = orient(rule.at);
  const base = m.actions.findIndex(a => a.id === m.events['pose.base']);
  const action = m.actions.find(a => a.id === m.events['touch.part.' + rule.from]);
  const firstMs = ends(action).at(-1);
  const joinMs = rule.from === 'paw' && mode === 0 ? 125 : 0;
  const mark = ['feather', 'star', 'drop', 'ripple', 'ring'].indexOf(rule.mark) + 1;
  assert.equal(trial.scene, control || wire.get(event));
  assert.deepEqual(trial.fixture, { seed: 19, adopt: utc, open: utc });

  let n = 0;
  function take(op, time) {
    const i = trial.inputs[n++];
    assert(i && i.op === op, 'expected ' + op + ' at input ' + n);
    assert.equal(i.at, time, op + ' clock');
    return i.data;
  }
  function frame(f, join = false) {
    assert.deepEqual([f.event, f.clip, f.action, f.left, f.physical, f.paused, f.reduced],
      [1000, base, base + 1, flip, physical(m, f.tile), +(mode === 5), +(mode === 9)]);
    assert.equal(f.rgba, book.raster(size, f.physical, flip).sha);
    assert.equal(f.flags & (transition | 0x41), join ? transition | 0x41 : 0x41);
    if (join) assert.equal(f.zones, 0);
    else {
      assert(m.actions[base].frames.includes(f.tile));
      if (mode) assert.equal(f.tile, m.actions[base].reduced);
    }
  }
  function hintFrame(f, time, remaining) {
    frame(f);
    assert.equal(f.flags & blocked, 0);
    // The idle loop runs from the Part deadline, including any return
    // join. A different yet valid base tile must not pass as this draw.
    const pose = m.actions[base];
    const beats = ends(pose);
    const age = (time - leave) % beats.at(-1);
    const beat = beats.findIndex(end => end > age);
    assert.equal(f.tile, mode ? pose.reduced : pose.frames[beat]);
    assert.equal(f.next_ms, mode ? remaining : Math.min(remaining, beats[beat] - age));
    hit(book, size, f, at, rule.to);
  }
  function probe(time, press, point, part, phase, remaining) {
    const p = take('chain_probe', time);
    assert.deepEqual([p.press, p.point, p.part, p.phase, p.remaining, p.after],
      [press, point, part, phase, remaining, 0]);
    if (phase === 2) hintFrame(p.frame, time, remaining);
    else frame(p.frame);
    return hit(book, size, p.frame, p.point, part);
  }
  function commit(time, press, expected) {
    const c = take('chain_commit', time);
    const pre = press - 1, cooldown = pre ? Math.max(0, 5000 - (time - start)) : 0;
    const count = pre + Number(cooldown === 0);
    assert.deepEqual(c, { press, event: expected, effect: 0, reused: -7,
      before: [65 + 5 * pre, pre, 0, cooldown], after: [65 + 5 * count, count, 0, cooldown || 5000] });
  }
  assert.deepEqual(take('life_sync', 0), [utc, 0]);
  if (size === 104) assert.equal(take('command', 0), 8);
  assert.deepEqual(take('bounds', 0), [0, 0, 1000, 720]);
  const [x, y] = take('drag', 0);
  const vx = (left ? -8 : 8) * size * 5 / 6;
  near(x, 450 - vx * 0.048);
  near(y, 720 - size - size / 3);
  assert.deepEqual(take('drag', 48), [450, y]);
  const release = take('release_2d', 48);
  near(release[0], vx);
  assert.equal(release[1], 0);
  const start = 848;
  if (mode) assert.equal(take('command', start), mode);
  assert.equal(take('chain_enable', start), 1);
  const from = probe(start, 1, orient(sourcePoint[rule.from].map(x => x / 256)), rule.from, 0, 0);
  commit(start, 1, 1014);

  const leave = start + firstMs;
  const nextDraw = t => clock === 'next' || [0,16,33].includes(t % 50) ? t : t + tick(t);
  const readyAt = nextDraw(leave + joinMs);
  for (let t = nextDraw(leave); t < readyAt;) {
    const { frame: f, ms } = take('return_join', t);
    frame(f, true);
    const beat = Math.floor((t - leave) * 24 / 1000);
    assert.equal(f.tile, m.transitions.path[6 - beat]);
    assert.equal(f.flags & blocked, 0);
    assert.equal(f.next_ms, Math.ceil((beat + 1) * 1000 / 24) - (t - leave));
    assert.equal(ms, clock === 'next' ? f.next_ms : tick(t));
    t += ms;
  }
  const ready = take('chain_ready', readyAt);
  const window = 250 - (readyAt - leave - joinMs);
  assert.deepEqual([ready.phase, ready.mark, ready.event, ready.at, ready.remaining, ready.join_ms],
    [1, mark, event, at, window, joinMs]);
  hintFrame(ready.frame, readyAt, window);
  if (control !== 'unshown') {
    assert.deepEqual(take('chain_present', readyAt),
      { phase: 2, remaining: 6000, same_token: true, frame: ready.frame });
  }
  if (control) {
    const delay = { '6000': 6000, '6001': 6001, dismiss: 5980, cancel: 250, reset: 250,
      unshown: window, '4999': start + 4999 - readyAt, '5000': start + 5000 - readyAt }[control];
    const time = readyAt + delay;
    if (control === 'dismiss') assert.equal(take('chain_dismiss', time), 20);
    const shown = ['cancel', 'reset', '4999', '5000'].includes(control);
    probe(time, 2, at, rule.to, shown ? 2 : 0, shown ? 6000 - delay : 0);
    if (control === 'reset') assert.equal(take('chain_reset', time), 0);
    if (control === 'cancel') assert.equal(take('chain_cancel', time), 2);
    else commit(time, 2, ['4999','5000'].includes(control) ? event : 1014);
    assert.equal(take('stale_dismiss', time), -7);
    assert.deepEqual(trial.rows, []);
  } else {
    assert.equal(take('command', readyAt), 14);
    for (const delay of [250, 5999]) {
      const h = take('chain_hover', readyAt + delay);
      assert.deepEqual([h.phase, h.remaining], [2, 6000 - delay]);
      hintFrame(h.frame, readyAt + delay, h.remaining);
    }
    const target = mode === 5 && rule.to === 'paw' ? orient([162.5 / 256, 221.5 / 256]) : at;
    const drawn = trial.inputs[n - 1].data.frame;
    probe(readyAt + 5999, 2, target, rule.to, 2, 1);
    assert.deepEqual(trial.inputs[n - 1].data.frame, drawn);
    const finish = readyAt + 5999 + 320;
    commit(finish, 2, event);
    const end = take('chain_end', finish + 2000);
    assert.equal(end.event, 1000);
    assert(end.quiet[0] > 10000 && end.quiet[0] - end.quiet[1] === finish + 2000 - readyAt);
    const [a, b] = trial.rows;
    assert.deepEqual(trial.rows.map(r => r.event), [1014, event]);
    assert.deepEqual([a.param, a.start, a.end, a.clip, b.start], [from, start, nextDraw(leave), action.id, finish]);
    assert.deepEqual(b.param, { from: rule.from, to: rule.to, left: Boolean(left) });
    assert.deepEqual([a.frames[0].left, b.frames[0].left], [flip, flip]);
    assert.deepEqual([a.life.reward_ms, b.life.reward_ms, a.life.mood, b.life.mood], [5000, 5000, 70, 75]);
  }
  assert.equal(n, trial.inputs.length);
}

// Replay the ordered semantic API transcript against an independent
// clock. Input, output state, render start and wake must all agree.
// Neither a late frame nor a different round can supply an ending.
const OPEN = 1, BEGIN = 2, RELEASE = 3, FIXED = 4, WIND = 5, RESET = 6, CLOSE = 7, STATE = 8;
const CLOSED = 0, IDLE = 1, BLOWING = 2, WAIT = 3, LIFTING = 4, POPPING = 5, READY = 6;

function bubbleHost(m, size, trial, left, reduced) {
  const pose = ends(m.actions.find(a => a.id === m.events['pose.base']));
  let n = 0, at = 0, opened = 0, panel = 0;
  function take(op) {
    const input = trial.inputs[n++];
    assert(input && input.op === op, trial.scene + ' expected ' + op + ' #' + n);
    assert.equal(input.at, at, op + ' awake ms');
    return input.data;
  }
  const advance = ms => { at += ms; };
  const sync = mask => assert.deepEqual(take('life_sync'), [utc + at, mask]);
  const bounds = () => assert.deepEqual(take('bounds'), [0, 0, 1000, 720]);
  assert.deepEqual(trial.fixture, { seed: 19, adopt: utc, open: utc });
  sync(0);
  if (size === 104) assert.equal(take('command'), 8);
  bounds();
  const [x, y] = take('drag');
  const vx = (left ? -8 : 8) * size * 5 / 6;
  near(x, 450 - vx * 0.048);
  near(y, 720 - size - size / 3);
  advance(48);
  assert.deepEqual(take('drag'), [450, y]);
  const release = take('release_2d');
  near(release[0], vx);
  assert.equal(release[1], 0);
  advance(800);
  if (reduced) assert.equal(take('command'), 9);

  let live;
  function expect(phase, round, size, next, expired = false) {
    // Outside play, the ordinary pose loop resumes, capped by the next
    // routine decision. The reduced idle pose has no scheduled draw.
    if (phase === CLOSED) {
      const age = (at - opened) % pose.at(-1);
      next = reduced ? 0 : Math.min(2000, pose.find(t => t > age) - age);
    }
    const flags = 1 | [2, 4, 0, 8, 0, 0, 4][phase] | (reduced ? 16 : 0) | (expired ? 32 : 0);
    const event = phase === LIFTING ? 1901 : phase === POPPING ? 1902 : 1000;
    live = { state: [phase ? panel : 0, round, phase, size, flags], event, next_ms: next };
  }
  function send(op, round = 0, rc = 0, token = panel) {
    if (op === OPEN) {
      opened = at;
      panel++;
      expect(IDLE, 0, 0, 12000);
    }
    if (op === CLOSE && !rc) expect(CLOSED, 0, 0);
    assert.deepEqual(take('bubble'), { op, panel: [STATE, OPEN].includes(op) ? 0 : token,
      round, rc, ...live }, trial.scene + ' bubble input #' + n + ' at ' + at);
  }
  function growth(round, age) {
    const units = reduced ? age < 600 ? 250 : age < 1200 ? 600 : 1000
      : 250 + Math.floor(750 * Math.max(0, Math.min(1420, age - 180)) / 1420);
    const next = reduced ? [600, 1200, 5000].find(t => age < t) - age
      : age < 180 ? 180 - age : age < 1600 ? Math.min(1600 - age, 33) : 5000 - age;
    expect(BLOWING, round, units, next);
  }
  function hold(round, duration) {
    const start = at;
    for (const age of new Set([179, 180, 599, 600, 1199, 1200, 1599, 1600, duration])) {
      if (age > duration) continue;
      at = start + age;
      growth(round, age);
      send(STATE);
    }
  }
  return { time: () => at, take, advance, sync, bounds, expect, send, growth, hold,
    done: () => assert.equal(n, trial.inputs.length, 'unexpected extra input') };
}

function bubbleControl(book, size, trial, left, reduced, fixed, popMs) {
  assert(trial && trial.scene === (fixed ? 'stale' : 'expired'));
  assert.deepEqual(trial.rows, []);
  const { advance, expect, send, growth, hold, take, done } = bubbleHost(book.m, size, trial, left, reduced);
  send(OPEN);
  if (fixed) {
    expect(WAIT, 1, 600, 2400);
    send(FIXED);
    advance(2399);
    expect(IDLE, 1, 0, 12000);
    send(RESET, 1);
    expect(WAIT, 2, 600, 2400);
    send(FIXED, 1);
    send(WIND, 1, -7);
    send(RESET, 1, -7);
    send(CLOSE, 2, -1);
    send(CLOSE);
    send(OPEN);
    expect(WAIT, 1, 600, 2400);
    send(FIXED);
    send(CLOSE, 0, -7, 1);
    send(WIND, 1, -7, 1);
    assert.equal(take('advance'), 5000);
    advance(5000);
    expect(READY, 1, 0, 2400 + popMs + 12000 - 5000);
    send(STATE);
    send(WIND, 1, -7);
    expect(WAIT, 2, 600, 2400);
    send(FIXED, 1);
    assert.equal(take('play_reset'), 0);
    expect(CLOSED, 0, 0);
    send(WIND, 2, -7);
  } else {
    for (const expired of [true, false]) {
      growth(1, 0);
      send(BEGIN);
      if (expired) {
        hold(1, 4999);
        advance(1);
        expect(IDLE, 1, 0, 12000, true);
        send(STATE);
        send(RELEASE, 1, -7);
      } else {
        advance(120);
        expect(IDLE, 1, 0, 12000);
        send(RESET, 1);
      }
      send(STATE);
      advance(11999);
      expect(IDLE, 1, 0, 1, expired);
      send(STATE);
      advance(1);
      expect(CLOSED, 0, 0);
      send(STATE);
      send(OPEN);
    }
    growth(1, 0);
    send(BEGIN);
    advance(120);
    send(CLOSE);
    send(RELEASE, 1, -7);
  }
  send(STATE);
  done();
}

function bubbleTrace(book, { size }, trial, left, reduced) {
  const { m } = book;
  const [liftAction, popAction] = m.actions.slice(-2);
  const fixed = trial.scene === 'bubble.fixed';
  assert(fixed || trial.scene === 'bubble.hold');
  assert.deepEqual(trial.rows.map(r => r.event), [1901, 1902]);
  const { time, take, advance, sync, bounds, expect, send, growth, hold, done } =
    bubbleHost(m, size, trial, left, reduced);
  function profile() {
    const quiet = 299750 - (time() - 848);
    const energy = 75 + (reduced ? 0 : Math.floor((300000 - quiet) / 2000));
    const options = fixed ? 3 : 0;
    assert.deepEqual(take('profile'), { same_identity: true, count: 1,
      settings: [size, 0, +reduced, options, options], life: [1, 1, 13, 77, 65, energy, 0, 0, 0, 0, quiet, 0] });
    return { energy, quiet };
  }
  sync(0);
  if (fixed) assert.equal(take('proactive_set'), 3);
  profile();
  send(OPEN);
  send(STATE);
  for (const round of [1, 2]) {
    const lift = round === 1;
    const op = fixed ? FIXED : BEGIN;
    const units = fixed ? 600 : lift ? 1000 : 250;
    if (!lift) send(op, 0, -7);
    if (fixed) expect(WAIT, round, units, 2400);
    else growth(round, 0);
    send(op, round - 1);
    send(op, round, -7);
    if (!fixed) {
      send(WIND, round, -7);
      if (!lift) send(RELEASE, 1, -7);
      hold(round, lift ? 1600 : 120);
      expect(WAIT, round, units, 2400);
      send(RELEASE, round);
    }
    send(STATE);
    send(RELEASE, round, -7);
    if (!lift) {
      send(WIND, 1, -7);
      send(RESET, 1, -7);
    }
    advance(2399);
    expect(WAIT, round, units, 1);
    send(STATE);
    if (!lift) advance(1);
    const action = lift ? liftAction : popAction;
    const duration = ends(action).at(-1);
    expect(lift ? LIFTING : POPPING, round, units, reduced ? duration : action.ms[0]);
    send(WIND, round, lift ? 0 : -7);
    send(STATE);
    for (const blocked of [BEGIN, FIXED, WIND, RESET]) send(blocked, round, -7);
    const r = trial.rows[round - 1];
    assert.deepEqual([r.start, r.end, r.clip, r.param], [time(), time() + duration, action.id,
      { left: Boolean(left), round, size: units }]);
    assert.deepEqual(r.life, { days: 1, energy: 75, flags: 0, mind: 0, mood: 65,
      quiet_ms: 299750 - (time() - 848), reward_ms: 0 });
    assert(r.frames.length);
    assert.equal(facing(m, r.frames[0].left), left);
    near(r.frames[0].x, 450 + (left ? -1 : 1) * 1.024 * size * 5 / 6);
    assert.equal(r.frames[0].y, 720 - size);
    advance(duration);
    expect(READY, round, 0, 12000);
    send(STATE);
  }
  send(CLOSE, 2, -1);
  if (fixed) send(CLOSE);
  else {
    advance(11999);
    expect(READY, 2, 0, 1);
    send(STATE);
    advance(1);
    expect(CLOSED, 0, 0);
  }
  send(STATE);
  sync(0);
  const saved = profile();
  sync(0);
  sync(8);
  sync(0);
  bounds();
  assert.deepEqual(take('reopen'), saved);
  profile();
  assert.deepEqual(take('panel_after_restart'), [0, 0, 0]);
  done();
  bubbleControl(book, size, trial.control, left, reduced, fixed, ends(popAction).at(-1));
}

// Seed 19 still owes every original animation, including both original
// first variants. The narrow work area prevents movement while it waits.
function checkIdleRow(book, record, row, prior = false) {
  const { event, frames, index, start, end } = row;
  const { clock, trial, size } = record;
  const star = book.pack === 'starmoon';
  const starts = star ? [3598, 176859, 60271, 383381, 40673, 99807, 458074, 513374, 22096]
    : prior ? [3598, 176859, 60271, 402587, 40673, 99807, 458694, 496047, 22096]
      : [3598, 533027, 60271, 176859, 40673, 99807, 402587, 458663, 22096];
  const origin = starts[event - 1201];
  const lead = star ? [63, 42, 0, 0, 84, 84, 0, 42, 42][event - 1201] : 0;
  const action = book.m.actions[index];
  const cuts = ends(action);
  const atOrAfter = t => clock === 'next' || [0, 16, 33].includes(t % 50) ? t : t + tick(t);
  assert.equal(trial.scene, 'idle');
  assert.deepEqual(trial.fixture, { seed: 19, adopt: utc, open: utc });
  assert.deepEqual([row.clip, row.name], [[book.m.events[wire.get(event)]].flat()[0], wire.get(event)]);
  assert.equal(action.id, row.clip);
  assert.equal(start, atOrAfter(origin + lead), 'first visible idle beat');
  assert.equal(end, atOrAfter(origin + cuts.at(-1)), 'idle duration');
  const seen = new Set();
  let now = start;
  for (const f of frames) {
    const age = now - origin;
    const beat = cuts.findIndex(t => t > age);
    assert(beat >= 0);
    const wait = cuts[beat] - age;
    assert.equal(f.at, now);
    assert.equal(f.next_ms, wait);
    assert.equal(f.ms, clock === 'next' ? wait : tick(now));
    assert.equal(f.tile, action.frames[beat], action.id + ' beat ' + beat);
    assert.equal(f.physical, physical(book.m, f.tile));
    assert.equal(f.left, frames[0].left);
    assert.equal(f.flags, 0x700e0);
    assert.equal(f.support, 'none');
    assert.equal(f.x, 0);
    assert.equal(f.y, 720 - size);
    seen.add(beat);
    now += f.ms;
  }
  assert.equal(now, end);
  assert.equal(seen.size, action.frames.length);
}

// The first observation is immediately after setup (398 ms for placement).
// No menu, synthetic event, skipped prefix or unrecorded contact is allowed.
const idleCases = [['empty', 20], ['placed', 20], ['stand', 12], ['stand', 4]];
function idleSession(book, size, phase, record, scene, seed) {
  const { ticks, rasters, ...meta } = record;
  const { m } = book;
  const stand = scene === 'stand', placed = scene === 'placed';
  const floor = 720 - size;
  const end = stand ? seed === 12 ? 5300 : 5480 : 300000;
  const calls = [{ at: 0, op: 'life_sync', data: [utc, 0] }];
  if (size === 104) calls.push({ at: 0, op: 'command', data: 8 });
  calls.push({ at: 0, op: 'bounds', data: [0, 0, 1000, 720] });
  if (placed) calls.push({ at: 0, op: 'drag', data: [400, floor] }, { at: 48, op: 'drag', data: [400, floor] },
    { at: 48, op: 'release_2d', data: [0, 0] });
  if (stand) calls.push({ at: 0, op: 'command', data: 4 });
  assert.deepEqual(meta, { format: 1, core: book.core, pack: 'qingya', manifest: book.manifest,
    atlas: m.sha256['atlas.png'], size, phase, origin: placed ? 398 : 0,
    trial: { fixture: { seed, adopt: utc, open: utc }, scene, inputs: calls, rows: [] } });
  const cells = new Set();
  const zones = Object.keys(m.zones).sort();
  const [activity, curiosity] = { 20: [97, 26], 12: [72, 48], 4: [84, 91] }[seed];
  let now = 0;
  const samples = ticks.map((row, i) => {
    assert.equal(row.length, 5);
    const [at, position, frame, support, life] = row;
    assert.equal(at, now);
    assert.equal(position.length, 3);
    const [x, y, extent] = position;
    assert.equal(extent, size);
    assert(x >= 0 && x <= 1000 - size && y === floor && support === 0);
    assert.equal(frame.length, 14);
    const [action, tile, flip, next, mood, adopted, paused, reduced, cell, clip, flags, zone, event, reserved] = frame;
    assert(frame.every(Number.isSafeInteger) && flip >= 0 && flip <= 1 && next > 0);
    assert(mood === 65 && adopted === 1 && !paused && !reduced && !reserved);
    assert(action === clip + 1 && m.actions[clip]);
    const a = m.actions[clip];
    const path = !!(flags & transition);
    const pose = event >= 1000 && event <= 1002;
    assert.equal(flags, 0x7c0e0 | Number(pose) | (event === 1002 ? 2 : 0) | (path ? transition : 0));
    assert.equal(zone, path ? 0 : zones.indexOf(a.zones) + 1);
    assert([m.events[wire.get(event)]].flat().includes(a.id), 'event/action mismatch');
    assert((path ? m.transitions.path : a.frames).includes(tile));
    assert.equal(cell, physical(m, tile));
    cells.add(cell * 2 + flip);
    if (placed) assert.equal(x, 400);
    if (stand) {
      assert.equal(x, ticks[0][1][0]);
      assert.equal(event, at < 3000 ? 1002 : at === end ? 1000 : seed === 12 ? 1202 : 1208);
    } else {
      assert([1000, 1001].includes(event) || event >= 1201 && event <= 1209 ||
        !placed && [1003, 1004, 1126].includes(event));
    }
    const energy = life[5], mind = life[8];
    assert(Number.isInteger(energy) && energy >= 0 && energy <= 100 && [0, 1, 2].includes(mind));
    assert.deepEqual(life, [1, 1, activity, curiosity, 65, energy, 0, 0, mind, 0, placed ? end - at : 0, 0]);
    assert.equal(at === end, i === ticks.length - 1);
    now += Math.min(end - at, phase === null ? next : tick(at + phase));
    return { at, x, y, tile, cell, clip, event, flags, next, flip, support };
  });
  assert.deepEqual(rasters, [...cells].sort((a, b) => a - b).map(key =>
    [key >> 1, key & 1, book.raster(size, key >> 1, key & 1).sha]));
  assert.equal(samples[0].event, stand ? 1002 : 1000);
  assert.equal(samples.at(-1).event, 1000);
  assert.equal(ticks[0][4][5], 75);
  assert.equal(ticks.at(-1)[4][5], stand ? 68 : placed ? 100 : 33);
  const turns = verifyPlays(book, wire, samples, seed, phase === null ? 0 : 16, stand);
  const onsets = stand ? [3000] : placed ? [21035, 40239, 77740, 96230, 152266, 207772, 245625, 263842]
    : [3000, 21645, 51202, 65706, 96210, 110879, 140391, 155075, 199592, 213802, 246405, 260634, 290039];
  assert.deepEqual(turns.map(t => t.start), onsets);
  const variants = turns.filter(t => [27, 32].includes(t.action));
  if (stand) {
    const t = variants[0];
    assert.equal(t.end, end);
    const slot = [null, 0, 16, 33].indexOf(phase);
    assert.equal(t.first, (seed === 12 ? [3080, 3083, 3084, 3083] : [3167, 3183, 3167, 3167])[slot]);
    // Counterfactual only. 4/48 would hide the first cell at p0 and p33.
    if (seed === 12 && phase !== null) {
      const at48 = samples.some(f => f.at >= 3000 + Math.ceil(4000 / 48) && f.at < 3100);
      assert.equal(at48, phase === 16);
    }
  } else {
    assert.deepEqual(variants.map(t => [t.from, t.action]), placed ? [[1000, 32], [1000, 27]]
      : [[1001, 32], [1000, 27], [1000, 32], [1001, 27]]);
  }
  return { scene, seed, phase, end, ticks: ticks.length, turns };
}

function checkIdle(book, size, phase, raw) {
  const data = raw.toString();
  assert(data.endsWith('\n'));
  const records = data.slice(0, -1).split('\n').map(line => JSON.parse(line));
  assert.equal(records.length, idleCases.length);
  const verify = (r, i) => idleSession(book, size, phase, r, ...idleCases[i]);
  const trials = records.map(verify);
  const rejected = [];
  function corrupt(name, i, edit) {
    const r = structuredClone(records[i]);
    edit(r);
    assert.notDeepEqual(r, records[i], name);
    assert.throws(() => verify(r, i), assert.AssertionError, name);
    rejected.push(name);
  }
  const play = r => r.ticks.filter(t => t[0] >= 3000 && t[0] < r.ticks.at(-1)[0] && !(t[2][10] & transition));
  const cell = (t, tile) => { t[2][1] = tile; t[2][8] = tile; };
  corrupt('menu', 0, r => { r.trial.inputs.push({ at: 51202, op: 'perform', data: 3 }); });
  corrupt('manual displacement', 1, r => { r.ticks[1][1][0]++; });
  corrupt('false stand', 2, r => { r.trial.inputs.pop(); });
  corrupt('missing first beat', 2, r => { r.ticks.splice(r.ticks.indexOf(play(r)[0]), 1); });
  corrupt('same tile later beat', 2, r => { play(r)[0][2][3] = 150; });
  corrupt('old join', 2, r => { r.ticks.find(t => t[0] === 3000)[2][3] = 21; });
  corrupt('wrong join order', 3, r => { cell(r.ticks.find(t => t[0] === 3000), 3); });
  corrupt('reordered legal tiles', 3, r => {
    const a = play(r).find(t => t[2][1] === 115), b = play(r).find(t => t[2][1] === 116);
    cell(a, 116);
    cell(b, 115);
  });
  corrupt('wrong owner', 2, r => { cell(play(r)[0], 114); });
  corrupt('forged raster', 2, r => { r.rasters[0][2] = r.rasters[1][2]; });
  corrupt('wrong physical', 3, r => { play(r)[0][2][8]++; });
  corrupt('no return', 3, r => { r.ticks.pop(); });
  corrupt('early end', 2, r => { r.ticks.at(-1)[0]--; });
  corrupt('skipped rotation', 0, r => { r.ticks.find(t => t[2][0] === 27)[2][0] = 30; });
  return { sha256: sha(raw), trials, rejected };
}

function verifyRow(book, record, row, mode = 0) {
  const { m } = book;
  const { trial, size, clock } = record;
  const { event, name, param, frames, index, clip } = row;
  assert.equal(name, wire.get(event));
  assert.equal(clip, m.actions[index].id);
  assert(binding(m, row).includes(clip), 'wrong clip ' + name);
  const first = frames[0];
  assert.equal(row.life.flags & 4, 0);
  if (event === 1115) assert.equal(row.start, 245);
  if (event >= 1201 && event <= 1209) checkIdleRow(book, record, row);
  if (isReturn(event)) reunion(record, row);
  assert([0, 1].includes(first.left));
  let at = row.start;
  let second;
  for (const f of frames) {
    assert.equal(f.at, at);
    assert(Number.isSafeInteger(f.ms) && f.ms > 0);
    assert(Number.isSafeInteger(f.next_ms) && f.next_ms > 0);
    assert(f.ms <= (clock === 'next' ? f.next_ms : 17));
    assert.equal(f.left, first.left);
    assert(f.event === event && f.clip === index && f.action === index + 1 && f.reserved === 0,
      'main action identity changed');
    assert(f.reduced === +(mode === 9) && f.paused === +(mode === 5));
    assert.equal(f.rgba, book.raster(size, f.physical, f.left).sha);
    assert.equal(f.flags & transition, 0, 'transition');
    assert(m.actions[index].frames.includes(f.tile), 'not an original action tile');
    assert.equal(f.physical, physical(m, f.tile));
    assert(f.physical < book.count);
    assert(['none', 'A', 'B'].includes(f.support));
    assert(f.x >= 0 && f.x <= 1000 - size && f.y >= 0 && f.y <= 720 - size);
    if (roam(event)) {
      assert.equal(f.support, 'none');
      assert.equal(f.flags & 0x500008, [1601, 1604].includes(event) ? 0 : 0x100008);
    }
    if (event >= 1501 && event <= 1505 || event === 1116 || event === 1117) assert.equal(f.support, 'A');
    if (!second && f.physical !== first.physical) second = f;
    at += f.ms;
  }
  assert.equal(at, row.end);
  const side = facing(m, first.left);
  const sequence = trial.scene.startsWith('chain.');
  if (isAnswer(event)) answer(record, row, side, mode);
  if (isReturn(event) || isAnswer(event) || sequence || bubble.has(event)) show(record, row, m.actions[index], mode);
  if (mode === 9) {
    assert(!second && row.different_ms === 0);
    assert.equal(first.tile, m.actions[index].reduced);
    return { event, left: side, cells: [first.physical] };
  }
  assert(second, 'one physical cell');
  assert.equal(row.different_ms, second.at - row.start);
  if (clock === 'next') {
    if (event === 1007) assert.equal(row.different_ms, 56);
    if (event === 1107) assert.deepEqual([row.different_ms, row.end - row.start], [32, 64]);
    if ([1108, 1109, 1114, 1123, 1124, 1126].includes(event)) {
      assert.deepEqual([row.different_ms, row.end - row.start], [40, 80]);
    }
  }
  const changed = book.change(size, first.physical, second.physical);
  assert(changed > 0, 'no visible change for ' + name);
  if (!sequence && [1013, 1014, 1017].includes(event)) touch(book, trial, row);
  if (event === 1018 || event === 1016 && param.via === 'menu') {
    const play = trial.inputs.findLast(i => i.at <= row.start && i.op === 'perform');
    assert.equal(play.data, param.menu);
    if (event === 1018) {
      assert.equal(trial.scene, 'manual');
      assert.equal(play.at, row.start);
      assert.equal(play.at, 848 + 3000 * (param.menu - 1));
      show(record, row, m.actions[index], mode);
    }
  }
  if (roam(event)) {
    const fresh = trial.inputs.filter(i => i.op === 'roam_scene' && i.data.op === 3);
    assert.deepEqual(fresh.slice(0, 3).map(i => i.at), param.due);
    assert.equal(Boolean(facing(m, first.left)), param.left);
    const slack = clock === 'next' ? 0 : 17;
    for (const [i, delay] of [[1, 350], [2, 620]]) {
      const gap = param.due[i] - param.due[i - 1];
      assert(gap >= delay && gap <= delay + slack);
    }
    assert.deepEqual(fresh[0].data.windows, [['A', param.left ? 540 : 704, event >= 1604 ? 686 : 360,
      param.left ? 680 : 844, 720]]);
    const lift = trial.inputs.find(i => i.op === 'takeoff');
    assert.equal(lift.at, param.due[2]);
    assert.equal(lift.data[2] - lift.data[3], event >= 1604 ? 6 : 10);
    assert(fresh.length > 3 && fresh.every(i => i.data.rc === 0));
    for (const input of fresh) assert.deepEqual(input.data.windows, fresh[0].data.windows);
  }
  const cells = [first.physical, second.physical];
  if (ledge.has(event)) verifyLedgeFrames(m, record, row, cells);
  return { event, left: facing(m, first.left), cells, changed };
}

// The comparison runs are independent SINGLE opens. Keep their results
// in the index but never use them to fill a normal or legacy witness.
function companions(book, record, line) {
  const { trial } = record;
  const row = trial.rows.at(-1);
  const event = row.event;
  const left = facing(book.m, row.frames[0].left);
  const playing = chain.has(event);
  assert.equal(playing, trial.scene.startsWith('chain.'));
  const bubbles = trial.scene.startsWith('bubble.');
  assert.equal(bubbles, trial.rows.some(r => bubble.has(r.event)));
  if (!playing && !bubbles && !isAnswer(event)) return;
  const result = { line, scene: trial.scene, left };
  if (bubbles) bubbleTrace(book, record, trial, left, false);
  if (playing) {
    chainTrace(book, record, trial, event, left, 0);
    assert(Array.isArray(trial.controls));
    assert.deepEqual(trial.controls.map(t => t.scene), controls);
    for (const t of trial.controls) {
      const paused = ['6000', '6001', 'unshown'].includes(t.scene);
      chainTrace(book, record, t, event, left, paused ? 5 : 0, t.scene);
    }
    result.controls = controls;
  }
  for (const mode of playing ? [9, 5] : [9]) {
    const key = mode === 9 ? 'reduced' : 'paused';
    const t = trial[key];
    assert(t && t.scene === trial.scene);
    assert.deepEqual(t.fixture, trial.fixture);
    assert.deepEqual(t.rows.map(r => [r.event, r.clip, r.frames[0].left]),
      trial.rows.map(r => [r.event, r.clip, r.frames[0].left]));
    if (playing) chainTrace(book, record, t, event, left, mode);
    if (bubbles) bubbleTrace(book, record, t, left, true);
    result[key] = t.rows.map(r => verifyRow(book, { ...record, trial: t }, r, mode));
  }
  return result;
}

function expected(m) {
  const wanted = new Set();
  for (const [id] of wire) for (const side of [0, 1]) {
    if (side === 0 && [1115, 1501].includes(id) || side === 1 && id === 1502) continue;
    const add = key => wanted.add([id, side, key].join('/'));
    if (id === 1014) {
      for (const [zone, parts] of Object.entries(m.zones)) parts.forEach((_, i) => add(zone + '/' + i));
    } else if (id === 1016) {
      add('hover');
      add('menu');
    } else if (id === 1018) {
      m.manual.forEach((_, i) => add(i + 1));
    } else if (id >= 1401 && id <= 1412) {
      for (const item of invites) if (item.invite.event === wire.get(id)) add(+item.id.slice(1));
    } else add('');
  }
  return wanted;
}

function key(row, left) {
  const { event, param } = row;
  let tag = '';
  if (event === 1014) tag = param.zone + '/' + param.rect;
  if (event === 1016) tag = param.via;
  if (event === 1018) tag = param.menu;
  if (event >= 1401 && event <= 1412) tag = param.line;
  return [event, left, tag].join('/');
}

// Keep all previous per-scene floors. Neither the 1014 chain opener nor
// the duplicated landing in a ledge trial can replace a legacy capture.
function checkFloors(book, records) {
  const star = book.pack === 'starmoon';
  const minima = {
    entry: 1, throw: 22, edge: 10, ledge: 6, ride: 8, idle: 12, 'return-1': 1, 'return-4': 1,
    touch: star ? 11 : 13, manual: star ? 6 : 7, 'high-five': 5, 'echo-chat': 16,
    ...Object.fromEntries(invites.map(l => [l.id, 1])),
    fly: 5, hop: 5, side: 3, balance: 2, fish: 2, nap: 2, nest: 2, cross: 5,
    'chain.pair': 2, 'chain.repeat': 2, 'bubble.hold': 2, 'bubble.fixed': 2
  };
  for (const [scene, count] of Object.entries(minima)) {
    const trials = records.filter(r => r.trial.scene === scene);
    assert(trials.length >= (scene === 'entry' ? 1 : 2));
    assert(trials.every(r => r.trial.rows.length >= count), 'missing ' + scene + ' observations');
  }
}

function check(book, records, size, clock) {
  checkFloors(book, records);
  const seen = new Set();
  const rows = [];
  const codes = new Set();
  const visits = [];
  let oldRows = 0;
  const legacy = new Set();
  const comparisons = [];
  const bubbles = [];
  for (const [line, record] of records.entries()) {
    assert.deepEqual([record.format, record.pack, record.size, record.clock, record.manifest, record.atlas],
      [1, book.pack, size, clock, book.manifest, book.m.sha256['atlas.png']]);
    assert.equal(record.core, book.core);
    const { inputs, rows: cases } = record.trial;
    assert(inputs.length && cases.length);
    let at = 0;
    for (const input of inputs) {
      assert(Number.isSafeInteger(input.at) && input.at >= at);
      at = input.at;
    }
    let context = record.trial.scene;
    try {
      verifyTrace(book.m, record);
      const { scene } = record.trial;
      if (scene === 'idle') {
        assert.deepEqual(cases.map(r => r.event), [1000, 1001, 1201, 1202, 1203, 1204, 1205, 1206, 1207, 1208, 1209, 1002]);
        assert.deepEqual(inputs.filter(i => i.at >= 848), [
          { op: 'bounds', at: 848, data: [0, 0, size, 720] },
          { op: 'command', at: 848, data: 3 },
          { op: 'command', at: 603548, data: 4 }
        ]);
      }
      const other = companions(book, record, line + 1);
      const newScene = scene.startsWith('bubble.');
      if (newScene) bubbles.push(other);
      else if (other) comparisons.push(other);
      const witness = cases.find(r => ledge.has(r.event));
      if (witness) visits.push([scene, witness.param.left]);
      if (!newScene && !scene.startsWith('chain.') && (!witness || scene === 'fly' || scene === 'hop')) {
        oldRows += cases.filter(r => !ledge.has(r.event)).length;
      }
      for (const [index, row] of cases.entries()) {
        context = [scene, index, row.name].join(' ');
        const result = verifyRow(book, record, row);
        const item = key(row, result.left);
        rows.push({ line: line + 1, index, item, ...result });
        seen.add(item);
        if (!newScene && !scene.startsWith('chain.')) legacy.add(item);
        codes.add(row.event);
      }
    } catch (e) {
      e.stack = [book.pack, size, clock].join('-') + '.jsonl:' + (line + 1) + ' ' + context + '\n' + e.stack;
      throw e;
    }
  }
  assert.deepEqual(codes, new Set(wire.keys()));
  assert.deepEqual(seen, expected(book.m));
  const prior = book.pack === 'starmoon' ? 209 : 215;
  const directions = new Set(rows.map(r => r.event + '/' + r.left)).size;
  const previous = rows.filter(r => !bubble.has(r.event));
  assert.equal(new Set(previous.map(r => r.event + '/' + r.left)).size, 197);
  assert.equal(new Set(previous.map(r => r.item)).size, prior + 24);
  assert.equal(previous.length, book.pack === 'starmoon' ? 289 : 295);
  assert.equal(directions, 201);
  assert.equal(seen.size, prior + 28);
  assert.deepEqual(legacy, new Set(previous.filter(r => !chain.has(r.event)).map(r => r.item)));
  assert.equal(legacy.size, prior + 20);
  assert.equal(comparisons.length, 36);
  assert.equal(comparisons.filter(r => r.paused).length, 4);
  assert.equal(rows.length, previous.length + 8);
  // Both paths are mandatory for each event/side. Count the pair once
  // in the public matrix. Neither reduced nor control rows earn credit.
  assert.deepEqual(bubbles.map(b => [b.line, b.scene, b.left]),
    [[76, 'bubble.hold', 1], [77, 'bubble.fixed', 1], [78, 'bubble.hold', 0], [79, 'bubble.fixed', 0]]);
  assert.equal(records.length, 79);
  assert(oldRows >= prior + 36);
  const scenes = ['fly', 'hop', 'side', 'balance', 'fish', 'nap', 'nest', 'cross'];
  assert.deepEqual(visits.sort(), scenes.flatMap(s => [[s, true], [s, false]]).sort());
  return { required: seen.size, events: codes.size, directions, oldRows, rows, comparisons, bubbles };
}

// Reject in-memory mutations of real output. Never edit the source records.
function negatives(book, records) {
  const record = records[0];
  const names = [];
  const reject = (name, run) => {
    assert.throws(run, assert.AssertionError, name);
    names.push(name);
  };
  const frame = (name, mutate) => {
    const row = structuredClone(record.trial.rows[0]);
    mutate(row);
    reject(name, () => verifyRow(book, record, row));
  };
  frame('transition', r => { r.frames[0].flags |= transition; });
  frame('zero-time', r => { r.frames[0].ms = 0; });
  frame('physical-alias', r => { r.frames[0].physical++; });
  frame('wrong-clip', r => { r.clip = 'pose.base'; });
  frame('single-cell', r => {
    for (const f of r.frames) {
      f.tile = r.frames[0].tile;
      f.physical = r.frames[0].physical;
    }
  });
  const corrupt = (name, scene, mutate) => {
    const i = records.findIndex(r => r.trial.scene === scene);
    assert(i >= 0);
    const copy = structuredClone(records[i]);
    mutate(copy.trial, copy);
    reject(name, () => check(book, records.with(i, copy), record.size, record.clock));
  };
  corrupt('wrong-pack', 'entry', (_, r) => { r.pack = packs.find(p => p !== r.pack); });
  corrupt('idle-pulse', 'B35', t => { t.inputs.find(i => i.data?.idle === 1).data.idle = 2; });
  corrupt('stale-yes', 'B07', t => { t.inputs.find(i => i.data?.op === 6).data.ticket_changed = false; });
  corrupt('transparent-touch', 'touch', t => { t.inputs.find(i => i.op === 'probe_commit').data.point = [0, 0]; });
  reject('missing-entry', () => check(book, records.slice(1), record.size, record.clock));

  const row = (t, e) => t.rows.find(r => r.event === e);
  const call = (t, op) => t.inputs.find(i => i.op === 'ledge' && i.data.op === op);
  corrupt('lost-blocker', 'side', t => {
    t.inputs.find(i => i.at === row(t, 1701).start && i.op === 'ledge').data.windows.shift();
  });
  corrupt('invented-reveal', 'side', t => { row(t, 1702).start--; });
  corrupt('missing-sample', 'balance', t => { t.inputs.splice(t.inputs.indexOf(call(t, 5)), 1); });
  corrupt('reversed-facing', 'balance', t => { for (const f of row(t, 1703).frames) f.left ^= 1; });
  corrupt('late-pair', 'fish', t => { row(t, 1704).pair.reverse(); });
  corrupt('spliced-frames', 'fish', t => {
    const frames = row(t, 1704).frames;
    const first = frames[0];
    assert(first.ms > 1);
    frames.splice(1, 0, { ...first, at: first.at + 1, ms: first.ms - 1 });
    first.ms = 1;
  });
  corrupt('changed-protection', 'fish', t => { row(t, 1704).life.quiet_ms++; });
  corrupt('missing-rest', 'fish', t => { t.inputs.find(i => i.op === 'life_sync' && i.data[1] === 1).data[1] = 0; });
  corrupt('wrong-energy', 'nap', t => { row(t, 1705).life.energy = 100; });
  corrupt('changed-seed', 'nap', t => { t.fixture.seed++; });
  corrupt('early-gate', 'nap', t => { row(t, 1705).param.gate--; });
  corrupt('corner-poll', 'nest', t => { call(t, 10).data.windows.push(wide); });
  corrupt('lost-departure', 'fly', t => { t.inputs.pop(); });
  corrupt('wrong-direction', 'cross', t => { call(t, 7).data.directions ^= 3; });
  corrupt('reused-ticket', 'cross', t => { call(t, 10).data.changed = false; });
  corrupt('changed-target', 'cross', t => { call(t, 10).data.windows[1][1]++; });
  corrupt('missing-air-refresh', 'cross', t => { t.inputs.splice(t.inputs.indexOf(call(t, 11)), 1); });
  corrupt('wrong-arc', 'cross', t => { row(t, 1713).frames[2].y++; });
  corrupt('roam-instead-of-cross', 'cross', t => { row(t, 1713).frames[0].flags ^= 0x500000; });
  corrupt('wrong-bank', 'cross', t => { row(t, 1714).frames[0].support = 'A'; });
  frame('mixed-event', r => { r.frames.at(-1).event = 1000; });
  frame('mixed-action', r => { r.frames.at(-1).action++; });
  frame('mixed-index', r => { r.frames.at(-1).clip++; });
  frame('reserved-bits', r => { r.frames.at(-1).reserved = 1; });
  frame('same-raster', r => { r.frames.find(f => f.physical !== r.frames[0].physical).rgba = r.frames[0].rgba; });
  corrupt('removed-legacy-part', 'touch', t => { t.rows.splice(1, 1); });
  corrupt('wrong-b-number', 'B11', t => { t.rows[0].param.line = 7; });
  corrupt('different-day', 'B35', t => { t.fixture.open += day; });
  corrupt('early-yes', 'B20', t => { inputs(t, 'proactive').at(-2).at--; });
  corrupt('truncated-answer', 'B21', t => {
    const r = t.rows[0];
    r.end -= r.frames.pop().ms;
  });
  corrupt('absent-reduced-answer', 'B07', t => { delete t.reduced; });
  corrupt('motion-in-still', 'B35', t => { t.reduced.rows[0].frames[0].reduced = 0; });
  corrupt('early-return', 'return-1', t => { inputs(t, 'life_sync').at(-1).data[0]--; });
  corrupt('wrong-return-mind', 'return-4', t => { t.rows[0].life.mind = 0; });
  corrupt('invented-reduced-return', 'return-4', t => { one(t.reduced, 'no_reunion').data.events.push(1020); });
  corrupt('wrong-first-part', 'chain.pair', t => { inputs(t, 'chain_probe')[0].data.part = 'face'; });
  corrupt('wrong-first-hit', 'chain.pair', t => { inputs(t, 'chain_probe')[0].data.point = [0.01, 0.01]; });
  corrupt('missing-first-beat', 'chain.pair', t => { t.rows[0].frames.shift(); });
  corrupt('wrong-ready-phase', 'chain.repeat', t => { one(t, 'chain_ready').data.phase = 2; });
  corrupt('second-flip', 'chain.repeat', t => { const a = one(t, 'chain_ready').data.at; a[0] = 1 - a[0]; });
  corrupt('transition-hint', 'chain.repeat', t => { one(t, 'chain_ready').data.frame.flags |= transition; });
  corrupt('missing-present', 'chain.pair', t => { t.inputs.splice(t.inputs.indexOf(one(t, 'chain_present')), 1); });
  corrupt('fresh-token', 'chain.pair', t => { one(t, 'chain_present').data.same_token = false; });
  corrupt('stolen-hover', 'chain.pair', t => { inputs(t, 'chain_hover')[0].data.frame.flags |= 0x1000; });
  corrupt('expired-press', 'chain.repeat', t => { inputs(t, 'chain_probe')[1].at++; });
  corrupt('reused-press', 'chain.pair', t => { inputs(t, 'chain_commit')[1].data.press = 1; });
  corrupt('no-late-confirmation', 'chain.pair', t => { inputs(t, 'chain_commit')[1].at -= 320; });
  corrupt('extra-reward', 'chain.pair', t => { inputs(t.controls.at(-2), 'chain_commit')[1].data.after[0] += 5; });
  corrupt('expired-pair', 'chain.pair', t => { inputs(t.controls[0], 'chain_commit')[1].data.event = 1801; });
  corrupt('missing-cancel', 'chain.repeat', t => { t.controls.splice(3, 1); });
  corrupt('wrong-end-cell', 'chain.repeat', t => { t.rows[1].frames[0].tile++; });
  corrupt('missing-pause', 'chain.repeat', t => { delete t.paused; });
  corrupt('moving-reduced-end', 'chain.pair', t => { t.reduced.rows[1].frames[0].tile = t.rows[1].frames[0].tile; });
  corrupt('lost-hand-placement', 'chain.pair', t => { one(t, 'chain_end').data.quiet[1] = 0; });
  assert.equal(names.length, 64);
  bubbleNegatives(book, record.size, corrupt);
  assert.equal(names.length, 94);
  corrupt('idle-wrong-seed', 'idle', t => { t.fixture.seed++; });
  corrupt('idle-from-menu', 'idle', t => { t.inputs.splice(-1, 0, { op: 'perform', at: 500000, data: 1 }); });
  corrupt('idle-reordered', 'idle', t => { [t.rows[3], t.rows[4]] = [t.rows[4], t.rows[3]]; });
  corrupt('idle-next', 'idle', t => { row(t, 1208).frames[1].next_ms++; });
  corrupt('idle-late', 'idle', t => {
    const r = row(t, 1202);
    r.end -= r.frames.pop().ms;
  });
  corrupt('manual-wrong-beat', 'manual', t => { row(t, 1018).frames.at(-1).next_ms++; });
  // A complete real manual clip with matching event/clip/action numbers
  // on every frame cannot satisfy an original seed-19 idle obligation.
  for (const [event, clip] of [[1202, 'canopy'], [1208, 'post']]) {
    corrupt('substituted-' + event, 'idle', t => {
      const candidate = records.find(r => r.trial.scene === 'manual').trial.rows
        .find(r => r.clip === (book.pack === 'qingya' ? clip : 'play.roll'));
      const copy = structuredClone(candidate);
      for (const f of copy.frames) f.event = event;
      Object.assign(row(t, event), copy, { event, name: wire.get(event), param: null });
    });
  }
  assert.equal(names.length, 102);
  return names;
}

function bubbleNegatives(book, size, corrupt) {
  const hold = (name, mutate) => corrupt('bubble-' + name, 'bubble.hold', mutate);
  const fixed = (name, mutate) => corrupt('bubble-' + name, 'bubble.fixed', mutate);
  const find = (t, op, rc = 0) => inputs(t, 'bubble').find(i => i.data.op === op && i.data.rc === rc);
  const age = (t, dt) => inputs(t, 'bubble').find(i => i.at === 848 + dt);
  hold('early-release', t => { find(t, RELEASE).at--; });
  hold('held-fixed', t => { find(t, BEGIN).data.op = FIXED; });
  fixed('no-activation', t => { t.inputs.splice(t.inputs.indexOf(find(t, FIXED)), 1); });
  hold('early-full', t => { age(t, 1599).data.state[3] = 1000; });
  hold('poll-at-cap', t => { age(t, 1600).data.next_ms = 33; });
  hold('smooth-reduced', t => { age(t.reduced, 599).data.state[3] = 599; });
  hold('poll-reduced', t => { age(t.reduced, 1200).data.next_ms = 33; });
  fixed('late-wind', t => { find(t, WIND).at++; });
  hold('early-pop', t => { t.rows[1].start--; });
  fixed('wind-after-deadline', t => {
    inputs(t, 'bubble').find(i => i.data.op === WIND && i.data.state[2] === POPPING).data.rc = 0;
  });
  hold('double-release', t => { find(t, RELEASE, -7).data.rc = 0; });
  fixed('wrong-round', t => { find(t, WIND).data.round = 2; });
  fixed('stale-close', t => { find(t.control, CLOSE, -7).data.rc = 0; });
  fixed('rebound-token', t => { find(t.control, CLOSE, -7).data.panel = 2; });
  fixed('lost-reset', t => { t.control.inputs.splice(t.control.inputs.indexOf(one(t.control, 'play_reset')), 1); });
  fixed('late-replay', t => { age(t.control, 7399).data.event = 1902; });
  hold('late-up', t => { find(t.control, RELEASE, -7).data.rc = 0; });
  hold('lost-expiry', t => { age(t.control, 5000).data.state[4] &= ~32; });
  hold('idle-extends', t => { age(t.control, 16999).data.next_ms++; });
  hold('wrong-identity', t => { inputs(t, 'profile').at(-1).data.same_identity = false; });
  fixed('saved-options', t => { inputs(t, 'profile').at(-1).data.settings[4] = 0; });
  hold('reward', t => { t.rows[1].life.reward_ms = 5000; });
  fixed('habit', t => { inputs(t, 'profile')[1].data.life[7]++; });
  hold('reopened-panel', t => { one(t, 'panel_after_restart').data[1] = IDLE; });
  hold('truncated-pop', t => { t.rows[1].frames.pop(); });
  fixed('missing-still', t => { delete t.reduced; });
  // Replace a whole beat by a real alternate from the same clip, with
  // its correct RGBA. A simple binding or two-cell check would accept it.
  hold('skipped-second', t => {
    const r = t.rows[0];
    const [a, b] = ends(book.m.actions[r.index]);
    for (const f of r.frames.filter(f => f.at - r.start >= a && f.at - r.start < b)) {
      const { tile, physical, rgba } = r.frames[0];
      Object.assign(f, { tile, physical, rgba });
    }
    r.different_ms = r.frames.find(f => f.tile !== r.frames[0].tile).at - r.start;
  });
  fixed('animated-still', t => {
    const { tile, physical, rgba } = t.rows[1].frames[0];
    Object.assign(t.reduced.rows[1].frames[0], { tile, physical, rgba });
  });
  hold('reflected-pop', t => {
    for (const f of t.rows[1].frames) {
      f.left ^= 1;
      f.rgba = book.raster(size, f.physical, f.left).sha;
    }
  });
  fixed('missing-side', t => { t.rows.pop(); });
}

// Only these Qingya observations can differ after the four-to-six Play
// rotation. Check both sides before projecting the changed fields out.
// The input operations, side, clips, rendered beats and controls still
// have to match the original baseline. Originals are never edited.
function comparable(book, record, prior) {
  if (book.pack !== 'qingya' || !['idle', 'B35', 'nap'].includes(record.trial.scene)) return record;
  const copy = structuredClone(record);
  const { trial, size, clock } = copy;
  const small = size === 96, exact = clock === 'next';
  if (trial.scene === 'idle') {
    for (const row of trial.rows.filter(r => [1202, 1204, 1207, 1208].includes(r.event))) {
      checkIdleRow(book, copy, row, prior);
      assert.equal(row.life.quiet_ms, Math.max(0, 300598 - row.start));
      assert.equal(row.different_ms, row.frames.find(f => f.tile !== row.frames[0].tile).at - row.start);
      // Each clock sees every beat, but may sample it a different number
      // of times. Compare all remaining ABI fields once per beat.
      const beats = [];
      for (const { at, ms, next_ms, ...frame } of row.frames) {
        if (beats.at(-1)?.tile === frame.tile) assert.deepEqual(frame, beats.at(-1));
        else beats.push(frame);
      }
      row.frames = beats;
      delete row.start;
      delete row.end;
      delete row.different_ms;
      delete row.life.quiet_ms;
    }
  } else if (trial.scene === 'B35') {
    // Free travel before the fixed topic can change x and rest credit.
    const seed = trial.fixture.seed;
    const [x, energy, reply] = (prior ? {
      11: [small ? 818.2 : 151.86666667, 100, 100], 1: [241.72, 100, 100], 18: [264.72, 99, 100]
    } : {
      11: [small ? 768.28 : 132.88666667, 94, 94], 1: [128.24, 98, 99], 18: [299.82666667, 100, 100]
    })[seed];
    for (const t of [trial, trial.reduced].filter(Boolean)) {
      const row = t.rows[0];
      assert.deepEqual([row.param.energy, row.life.energy], [energy, t === trial ? reply : energy]);
      delete row.param.energy;
      delete row.life.energy;
      for (const f of row.frames) {
        near(f.x, x);
        delete f.x;
      }
    }
  } else {
    // Each digest covers the ordered [time,event] activity pre-roll only.
    // First difference at 3000: 1204 (stomp) -> 1207 (roll), seed 20.
    const history = one(trial, 'activity').data;
    const traces = prior ? [
      '94cca1f705f7a6a57df80b2e99a777a6c8dd606c92f18352093bc72e17c19483',
      'be2cbf48bb78d63aec44067d2ba0c56b9840b3cbc59463e960ca10ca53ba964b',
      'ac79ac3dba0cec6cc3a5d590d7d938acd36194655cc1c5018a5dfdf469b383cc',
      '7aab616110d2e9d4c5dbe382f0114312982c7f8b878620df5fbd69895a6f804a'
    ] : [
      'ac89ef6edb0ecbda3f6a045c88397bf3c5799aca858dd3d85d212a48deb173ce',
      '9be3868d23fcb6da75137e9e4e8e88bf865ff8447e05fa3dd28b9844031635f8',
      '60f5746a982f1aed62f336c026c7da31b40f4ccdbfd5a2acbd90ea48fdb16545',
      'a979301bcd70be08d67d66c7a648504dd5bd5b7f5e1d229965c14787a78d897a'
    ];
    assert.equal(sha(JSON.stringify(history.events)), traces[(small ? 0 : 2) + Number(!exact)]);
    delete history.events;
    const calls = inputs(trial, 'ledge');
    near(calls[0].data.x, prior ? small ? 135.12 : 231.7 : small ? 140.72 : 222.81666667);
    delete calls[0].data.x;
    const finish = one(trial, 'visit_end').data;
    const rest = prior ? 1201 : 1203;
    const cut = prior ? exact ? 120418 : 120433 : exact ? 124078 : 124083;
    const resume = prior ? exact ? 133414 : 133416 : exact ? 133622 : 133633;
    assert.deepEqual(finish.events, [[116398, 1000], [119398, rest], [cut, 1000],
      [124598, 1705], [exact ? 125738 : 125750, 1000], [resume, 1001]]);
    delete finish.events;
    for (const { at, data } of calls) if (at >= 119398 && at < 124078) {
      assert.deepEqual([data.event, data.flags], at < cut ? [rest, 508128] : [1000, 508129]);
      delete data.event;
      delete data.flags;
    }
    const lastPose = calls.find(c => c.at === 133598);
    assert.equal(lastPose.data.event, lastPose.at >= resume ? 1001 : 1000);
    delete lastPose.data.event;
    const states = [one(trial, 'settled').data, ...trial.rows.map(r => r.life), finish, one(trial, 'reopen').data];
    assert.deepEqual(states.map(s => s.energy), prior ? [19, 19, 26, 35, 36] : [18, 18, 41, 47, 48]);
    for (const s of states) delete s.energy;
  }
  return copy;
}

const oldQingya = '72058adac3b9fb9ec58898401e3c838bed4b7b367de9d46cf685d89770137b50';

function compareNatural(directory, book, name, size, clock, data, current) {
  const raw = readFileSync(join(directory, 'companion', name));
  const index = JSON.parse(readFileSync(join(directory, 'companion', 'index.json')))[name];
  const baseline = { ...book, core: '0.16.0' };
  const star = book.pack === 'starmoon';
  if (!star) {
    baseline.manifest = oldQingya;
    baseline.m = { ...book.m, version: '1.5.0',
      events: { ...book.m.events, 'idle.play': 'raindrop', 'idle.wave': 'wave' } };
  }
  const previous = checkCompanion(baseline, wire, size, clock, raw);
  assert.deepEqual(index, { sha256: sha(raw), ...previous });
  const parse = b => b.toString().trimEnd().split('\n').map(line => JSON.parse(line));
  const old = parse(raw);
  for (const [i, record] of parse(data).entries()) {
    const before = old[i];
    if (star) {
      assert.deepEqual(before, { ...record, core: baseline.core });
      continue;
    }
    const { ticks, rasters, ...fields } = record;
    const { ticks: prior, rasters: oldRasters, ...oldFields } = before;
    assert.deepEqual(oldFields, { ...fields, manifest: baseline.manifest, core: baseline.core });
    const k = ticks.findIndex(t => t[0] === 3000);
    assert(k > 0);
    assert.deepEqual(prior.slice(0, k), ticks.slice(0, k));
    const first = t => [t[0], t[3][12], t[3][0]];
    const echo = record.fixture.seed === 15;
    assert.deepEqual(first(prior[k]), echo ? [3000, 1202, 30] : [3000, 1204, 33]);
    assert.deepEqual(first(ticks[k]), echo ? [3000, 1208, 8] : [3000, 1208, 32]);
    // Compare relative inputs after the changed offer. Both sides have
    // already passed their own absolute schedule, rasters and Play checks.
    const invariant = t => {
      const { events, draws, cells, first, end, invite, deadline, inputs, demo, reply, ...common } = t;
      if (!echo) return { ...common, first, end, invite, deadline, inputs };
      return { ...common, window: deadline - invite,
        relative: inputs.map(times => times.map(at => at - deadline)) };
    };
    assert.deepEqual(invariant(previous.trials[i]), invariant(current.trials[i]));
  }
  console.log(name, star ? '0.16 Companion: 10 sessions identical' :
    '0.16 Companion: 10 first differences at 3000 ms, seed 4 stomp -> post, seed 15 raindrop -> wave');
}

// 672f5bb emits 75 trials per file. Recompare the entire ordered prefix,
// including nested controls, input times and raster digests. Only these
// three fields of the file envelope changed when the new art was added.
function compare14(name, records, old, index, rejected) {
  const star = records[0].pack === 'starmoon';
  const manifest = star
    ? '52ba2b67e1a89f0037faba6e0f2fb727c0eef0493b2b6a0018d940f110f4d3d3'
    : '5d24adb6a09a6de320a31952817051ff67aceae48c5909f18be04c28af737909';
  const atlas = star
    ? '24031a47f647591d57b9a8148df332d00e839b294d2fabe394931e7b69192a3d'
    : 'fe44e1c51e6a0e812120bec82f1c7cbbd24c72a08a5eeb9cf441c934359942e3';
  assert.deepEqual([old.length, index.events, index.directions, index.required, index.rows.length],
    [75, 100, 197, star ? 233 : 239, star ? 289 : 295]);
  assert.deepEqual(index.rejected, rejected.slice(0, 64));
  let arrivals = 0, frames = 0;
  for (const [i, prior] of old.entries()) {
    assert.deepEqual(prior, { ...records[i], core: '0.14.0', manifest, atlas },
      name + ':' + (i + 1) + ' ' + prior.trial.scene + ' changed since 0.14');
    for (const row of prior.trial.rows) {
      arrivals++;
      frames += row.frames.length;
    }
  }
  assert.equal(arrivals, index.rows.length);
  console.log(name, '0.14 matched', old.length, 'lines,', arrivals, 'observations,', frames, 'frames');
}

// Desktop is opt-in. With it off, all three 0.17 matrices must still match,
// including idle rotation, rejected controls and natural Companion sessions.
// Unlike older packs, no scene fields or observations can be projected out.
function compare17(directory, baseline, results) {
  const index = JSON.parse(readFileSync(join(baseline, 'index.json')));
  assert.deepEqual(Object.keys(index).sort(), Object.keys(results).sort());
  for (const [name, result] of Object.entries(results)) {
    const before = readFileSync(join(baseline, name));
    const after = readFileSync(join(directory, name));
    assert.deepEqual(index[name], { ...result, sha256: sha(before) }, name + ' 0.17 index');
    assert.equal(sha(after), result.sha256, name + ' changed since validation');
    const old = before.toString().trimEnd().split('\n');
    const current = after.toString().trimEnd().split('\n');
    assert.equal(old.length, current.length, name + ' 0.17 row count');
    for (const [i, line] of current.entries()) {
      const record = JSON.parse(line);
      assert.deepEqual(JSON.parse(old[i]), { ...record, core: '0.17.0' }, name + ':' + (i + 1) + ' changed since 0.17');
    }
  }
  console.log(directory, 'matched all 0.17 traces and controls');
}

// Compare raw legacy traces from an independently verified checkout.
// Against 0.13 only the two welcomes and Qingya's three restaged replies
// can change pictures. B07 and B11 share one of those replies.
function compareLegacy(directory, book, name, input, result, data, natural) {
  const records = input.map(r => comparable(book, r, false));
  const { rejected } = result;
  const { pack, size, clock, platform } = records[0];
  const raw = readFileSync(join(directory, name));
  const index = JSON.parse(readFileSync(join(directory, 'index.json')))[name];
  assert.equal(index.sha256, sha(raw));
  const old = raw.toString().trimEnd().split('\n').map(line => comparable(book, JSON.parse(line), true));
  if (index.events === 102) {
    const core = old[0].core;
    assert(['0.15.0', '0.16.0'].includes(core));
    if (core === '0.16.0') compareNatural(directory, book, name, size, clock, data, natural);
    assert.deepEqual(index, { ...result, rejected: rejected.slice(0, 94), sha256: sha(raw) });
    assert.equal(old.length, records.length);
    const manifest = pack === 'starmoon' ? book.manifest : oldQingya;
    for (const [i, prior] of old.entries()) {
      assert.deepEqual(prior, { ...records[i], core, manifest }, name + ':' + (i + 1) + ' ' + prior.trial.scene);
    }
    console.log(name, core, old.length, 'trials,', index.rows.length, 'observations,', pack === 'starmoon'
      ? 'all frames identical' : 'checked rotation timing in idle, B35 and nap. All other trials identical.');
    return;
  }
  if (index.events === 100) return compare14(name, records, old, index, rejected);
  const star = pack === 'starmoon';
  assert.deepEqual([index.sha256, index.events, index.directions, index.required],
    [sha(raw), 98, 193, star ? 229 : 235]);
  const digest = star ? '914b82fc70f98e8fa887cdd7839cbabac941298847a773f5b0a99fe632755ede'
    : '4a40bc670dc08c9097d8581d9454f64703aeade5c9be9d16ced6d899799a2eb3';
  const current = records.filter(r => !r.trial.scene.startsWith('chain.') && !r.trial.scene.startsWith('bubble.'));
  assert.equal(old.length, current.length);
  let arrivals = 0, restaged = 0, identicalFrames = 0;
  for (const [i, prior] of old.entries()) {
    assert.deepEqual([prior.pack, prior.size, prior.clock, prior.platform, prior.core, prior.manifest],
      [pack, size, clock, platform, '0.13.0', digest]);
    const a = prior.trial, b = current[i].trial;
    assert.deepEqual([a.scene, a.fixture, a.inputs, a.rows.length],
      [b.scene, b.fixture, b.inputs.filter(i => i.op !== 'chain_enable'), b.rows.length]);
    for (const [j, row] of a.rows.entries()) {
      const other = b.rows[j];
      const fields = r => [r.event, r.name, r.param, r.life, r.start, r.end, r.frames[0].left];
      assert.deepEqual(fields(row), fields(other), name + ' ' + a.scene + ' arrival');
      arrivals++;
      if (isReturn(row.event) || !star && [1401, 1405, 1406].includes(row.event)) {
        assert.notDeepEqual(row.frames.map(f => f.physical), other.frames.map(f => f.physical));
        restaged++;
      } else {
        const frames = other.frames.map(({ event, clip, action, reserved, rgba, paused, reduced, ...f }) => f);
        assert.deepEqual(row, { ...other, frames }, name + ' ' + a.scene + ' original frames');
        identicalFrames += frames.length;
      }
    }
  }
  assert.deepEqual([arrivals, restaged], star ? [281, 4] : [287, 12]);
  console.log(name, '0.13 matched arrivals', arrivals, 'restaged', restaged, 'unchanged frames', identicalFrames);
}

// The independent 0.17 C client and the in-crate test must agree on
// every captured scene, even old partial observations (e.g. a moving
// throw) with no single clip deadline. Freeze that ordered transcript
// here as a final check against splicing or re-indexing edited evidence.
// Omit platform metadata and round fractional geometry to a micropoint.
const transcripts = {
  'starmoon-96-next.jsonl': 'ef98bf785f9441c592233d8293a1862a3dbb30571b0fb603d511eaef6e15573e',
  'starmoon-96-60hz.jsonl': 'fc523b7ac669c5c8fc1c13f4d59371a6f06737956bbf564e7cee983f8619813f',
  'starmoon-104-next.jsonl': '3604dafaee756387819a7c2a2e799bfd0cda7c6ba2168bce26836ee0a7c10bd7',
  'starmoon-104-60hz.jsonl': 'aa4c022832aad8bfe6aaeb768e0b6fc6f06da49e83cccb09d34f7bc74f7f3692',
  'qingya-96-next.jsonl': 'ef9cd4b1127879efd48850caddcd93e4bfb09ca48993d8d698e46722d8906cb3',
  'qingya-96-60hz.jsonl': 'e65076d93ae9c55b03b9c88799c88ec9b8a35ea456b07eb7dd71f23b334558d5',
  'qingya-104-next.jsonl': '961253c509bad5225c89e67ed92e4ea93370f08486cc28866f349a94e97131b1',
  'qingya-104-60hz.jsonl': 'ce53bfd2bebf3f44edbb5e8299416dd75f22e7fd270ec45bc90f224d18aeac92',
};

function checkTranscript(name, records, companion) {
  const trials = records.map(r => r.trial);
  const sessions = companion.toString().trimEnd().split('\n').map(line => JSON.parse(line).ticks);
  const canonical = JSON.stringify([trials, sessions], (_, n) =>
    typeof n === 'number' && !Number.isInteger(n) ? +n.toFixed(6) : n);
  assert.equal(sha(canonical), transcripts[name], name + ' ordered public input and frame transcript');
}

function main([cmd, path, baseline, ...more]) {
  assert(['atlas', 'verify', 'index', 'collect'].includes(cmd) && more.length === 0 &&
    (cmd === 'atlas' ? !path : path) && (!baseline || cmd === 'verify'),
  'Usage: atlas | collect NEW_DIR | index DIR | verify DIR [BASELINE_DIR]');
  const out = path && resolve(path);
  const prior17 = baseline && JSON.parse(readFileSync(join(baseline, 'starmoon-96-next.jsonl'), 'utf8')
    .split('\n', 1)[0]).core === '0.17.0';
  if (cmd === 'collect') {
    mkdirSync(out);
    const run = spawnSync('cargo', ['test', '--offline', '--locked', '-p', 'pet_core',
      '--lib', 'tests::profile::coverage', '--', '--nocapture'], {
      cwd: root, stdio: 'inherit',
      env: { ...process.env, CARGO_NET_OFFLINE: 'true', PV_EVENT_COVERAGE: out }
    });
    if (run.error) throw run.error;
    assert.equal(run.status, 0, 'SINGLE replay failed');
  }
  const report = {};
  let reduced = 0, reducedRows = 0, paused = 0;
  const natural = {};
  const idle = {};
  for (const pack of packs) {
    const book = atlas(pack);
    if (cmd === 'atlas') continue;
    if (pack === 'qingya') for (const size of [96, 104]) for (const phase of [null, 0, 16, 33]) {
      const name = ['qingya', size, phase === null ? 'next' : 'p' + phase].join('-') + '.jsonl';
      idle[name] = checkIdle(book, size, phase, readFileSync(join(out, 'idle', name)));
    }
    for (const size of [96, 104]) for (const clock of ['next', '60hz']) {
      const name = [pack, size, clock].join('-') + '.jsonl';
      const raw = readFileSync(join(out, name));
      const records = raw.toString().trimEnd().split('\n').map(line => JSON.parse(line));
      const result = check(book, records, size, clock);
      for (const { trial } of records) {
        if (trial.reduced?.rows.length) {
          reduced++;
          reducedRows += trial.reduced.rows.length;
        }
        if (trial.paused) paused++;
      }
      const rejected = negatives(book, records);
      report[name] = { sha256: sha(raw), ...result, rejected };
      const data = readFileSync(join(out, 'companion', name));
      natural[name] = { sha256: sha(data), ...checkCompanion(book, wire, size, clock, data) };
      checkTranscript(name, records, data);
      if (baseline && !prior17) compareLegacy(baseline, book, name, records, report[name], data, natural[name]);
      console.log(name, result.events, 'events,', result.required, 'required cases,', result.rows.length,
        'observations, min changed pixels', Math.min(...result.rows.map(row => row.changed)),
        'controls rejected', rejected.length);
    }
  }
  if (cmd === 'atlas') return;
  const results = Object.values(report);
  const total = results.reduce((sum, r) => sum + r.required, 0);
  const previous = rows => rows.filter(r => !bubble.has(r.event));
  assert.equal(results.reduce((sum, r) => sum + new Set(previous(r.rows).map(row => row.item)).size, 0), 1888);
  assert.equal(results.reduce((sum, r) => sum + previous(r.rows).length, 0), 2336);
  assert.equal(total, 1920);
  assert.equal(results.reduce((sum, r) => sum + r.rows.length, 0), 2400);
  assert.deepEqual([reduced, reducedRows, paused], [320, 384, 32]);
  console.log('Normal observations 2400, reduced sessions/rows', reduced, reducedRows, 'paused', paused);
  const extra = Object.values(natural);
  assert.equal(extra.flatMap(r => r.trials).length, 80);
  const controls = extra.flatMap(r => r.rejected);
  assert.equal(controls.length, 256);
  const companion = join(out, 'companion');
  for (const [dir, content] of [[out, report], [companion, natural], [join(out, 'idle'), idle]]) {
    if (dir !== out) {
      const files = Object.keys(content);
      if (cmd === 'verify') files.push('index.json');
      assert.deepEqual(readdirSync(dir).sort(), files.sort());
    }
    const index = join(dir, 'index.json');
    if (cmd !== 'verify') writeFileSync(index, JSON.stringify(content) + '\n', { flag: 'wx' });
    else assert.deepEqual(JSON.parse(readFileSync(index)), content);
    if (prior17) compare17(dir, join(baseline, relative(out, dir)), content);
  }
  const sessions = Object.values(idle).flatMap(r => r.trials);
  assert.equal(sessions.length, 32);
  console.log('Qingya: 32 continuous idle sessions,', sessions.flatMap(t => t.turns).length,
    'Play turns, controls rejected', Object.values(idle).flatMap(r => r.rejected).length);
  console.log('Companion 1: 80 autonomous trials in a separate matrix, controls rejected', controls.length);
  console.log('Checked both clocks, both sizes, both packs and', total, 'required cases.');
}

main(process.argv.slice(2));
