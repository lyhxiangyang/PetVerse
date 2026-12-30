// Offline verifier for Rust SINGLE replay. No GUI, tracked output, or
// permission to open installed pet data. Run from any working directory:
//   node tools/event-coverage.mjs atlas
//   node tools/event-coverage.mjs collect <new-directory>
//   node tools/event-coverage.mjs index <existing-rust-jsonl-directory>
//   node tools/event-coverage.mjs verify <directory>
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { decode, tile } from '../assets/tools/png.mjs';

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
assert.equal(wire.size, 98);
const roam = id => id >= 1601 && id <= 1606;
const ledge = new Set([1701, 1702, 1703, 1704, 1705, 1706, 1711, 1712, 1713, 1714]);
assert.deepEqual(new Set([...wire.keys()].filter(id => id >= 1700)), ledge);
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
  assert.equal(m.schema, 6);
  assert.equal(m.cell, 256);
  assert(['right', 'left'].includes(m.facing));
  assert.deepEqual([m.version, m.columns, m.rows, m.actions.length], pack === 'starmoon'
    ? ['0.12.0', 11, 23, 80] : ['1.3.0', 14, 15, 92]);
  assert.deepEqual(m.defaults, {});
  const png = read(dir + 'atlas.png');
  assert.equal(sha(png), m.sha256['atlas.png']);
  assert.equal(sha(read(dir + 'portrait.png')), m.sha256['portrait.png']);
  const image = decode(png);
  assert.deepEqual([image.width, image.height], [m.columns * m.cell, m.rows * m.cell]);
  const distinct = new Set();
  const count = pack === 'starmoon' ? 253 : 202;
  for (let i = 0; i < m.rows * m.columns; i++) {
    const pixels = tile(image, i).data;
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
  for (const [i, event] of [...ledge].entries()) {
    const name = wire.get(event);
    const action = m.actions.at(i - ledge.size);
    assert.equal(m.events[name], name);
    assert.equal(action.id, name);
    assert.equal(action.mirror ?? 'follow', 'follow');
    assert(!action.zones && !action.loop);
    const [a, b] = action.frames.map(t => physical(m, t));
    assert.notEqual(a, b);
    assert(action.ms[0] >= 40 && action.ms[0] <= 100 && action.ms[1] >= 40);
    for (const size of [96, 104]) assert(change(size, a, b) > 0, name + ' first pair');
  }
  console.log(pack, sha(png), count, 'visible unique cells');
  return { pack, m, count, manifest: sha(raw), alpha, change };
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

function matches({ rect, closed = [true, true, false, false] }, x, y) {
  return rect.every((edge, i) => {
    const coord = i % 2 ? y : x;
    return edge === coord ? closed[i] : i < 2 ? coord > edge : coord < edge;
  });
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

function verifyRow(book, record, row) {
  const { m } = book;
  const { trial, size, clock } = record;
  const { event, name, param, frames, index, clip } = row;
  assert.equal(name, wire.get(event));
  assert.equal(clip, m.actions[index].id);
  assert(binding(m, row).includes(clip), 'wrong clip ' + name);
  const first = frames[0];
  assert.equal(row.life.flags & 4, 0);
  if (event === 1115) assert.equal(row.start, 245);
  if (event === 1019 || event === 1020) {
    assert.equal(row.life.flags, 2);
    assert.equal(row.life.mind, event - 1019);
    const [sleep, wake] = trial.inputs.filter(i => i.op === 'life_sync').slice(-2);
    assert.deepEqual([sleep.data[1], wake.data[1], wake.data[0] - sleep.data[0]], [1, 0, 1800000]);
    assert(row.start >= wake.at + 750 && row.start < wake.at + 1000);
  }
  assert([0, 1].includes(first.left));
  let at = row.start;
  let second;
  for (const f of frames) {
    assert.equal(f.at, at);
    assert(Number.isSafeInteger(f.ms) && f.ms > 0);
    assert(Number.isSafeInteger(f.next_ms) && f.next_ms > 0);
    assert(f.ms <= (clock === 'next' ? f.next_ms : 17));
    assert.equal(f.left, first.left);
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
  if ([1013, 1014, 1017].includes(event)) touch(book, trial, row);
  if (event === 1018 || event === 1016 && param.via === 'menu') {
    const play = trial.inputs.findLast(i => i.at <= row.start && i.op === 'perform');
    assert.equal(play.data, param.menu);
  }
  if (event >= 1401 && event <= 1412) invitation(trial, row);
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

function check(book, records, size, clock) {
  const seen = new Set();
  const rows = [];
  const codes = new Set();
  const visits = [];
  let oldRows = 0;
  for (const [line, record] of records.entries()) {
    assert.deepEqual([record.format, record.pack, record.size, record.clock, record.manifest, record.atlas],
      [1, book.pack, size, clock, book.manifest, book.m.sha256['atlas.png']]);
    assert.equal(record.core, '0.13.0');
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
      const witness = cases.find(r => ledge.has(r.event));
      if (witness) visits.push([scene, witness.param.left]);
      if (!witness || scene === 'fly' || scene === 'hop') {
        oldRows += cases.filter(r => !ledge.has(r.event)).length;
      }
      for (const [index, row] of cases.entries()) {
        context = [scene, index, row.name].join(' ');
        const result = verifyRow(book, record, row);
        const item = key(row, result.left);
        rows.push({ line: line + 1, index, item, ...result });
        seen.add(item);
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
  assert.equal(directions, 193);
  assert.equal(seen.size, prior + 20);
  assert(oldRows >= prior + 36);
  const scenes = ['fly', 'hop', 'side', 'balance', 'fish', 'nap', 'nest', 'cross'];
  assert.deepEqual(visits.sort(), scenes.flatMap(s => [[s, true], [s, false]]).sort());
  return { required: seen.size, events: codes.size, directions, oldRows, rows };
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
  return names;
}

function main([cmd, path, ...more]) {
  assert(['atlas', 'verify', 'index', 'collect'].includes(cmd) && more.length === 0 &&
    (cmd === 'atlas' ? !path : path), 'Usage: atlas | collect NEW_DIR | index DIR | verify DIR');
  const out = path && resolve(path);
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
  for (const pack of packs) {
    const book = atlas(pack);
    if (cmd === 'atlas') continue;
    for (const size of [96, 104]) for (const clock of ['next', '60hz']) {
      const name = [pack, size, clock].join('-') + '.jsonl';
      const raw = readFileSync(join(out, name));
      const records = raw.toString().trimEnd().split('\n').map(line => JSON.parse(line));
      const result = check(book, records, size, clock);
      const rejected = negatives(book, records);
      report[name] = { sha256: sha(raw), ...result, rejected };
      console.log(name, result.events, 'events,', result.required, 'required cases,', result.rows.length,
        'observations, min changed pixels', Math.min(...result.rows.map(row => row.changed)),
        'controls rejected', rejected.length);
    }
  }
  if (cmd === 'atlas') return;
  const index = join(out, 'index.json');
  if (cmd !== 'verify') writeFileSync(index, JSON.stringify(report) + '\n', { flag: 'wx' });
  else assert.deepEqual(JSON.parse(readFileSync(index)), report);
  const total = Object.values(report).reduce((sum, r) => sum + r.required, 0);
  assert.equal(total, 1856);
  console.log('Checked both clocks, both sizes, both packs and', total, 'required cases.');
}

main(process.argv.slice(2));
