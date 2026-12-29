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
assert.equal(wire.size, 88);
const lines = JSON.parse(read('libs/pet-core/src/speech/zh-CN.json')).proactive.lines;
const invites = lines.filter(l => l.invite);
assert.equal(lines.length, 36);
assert.equal(invites.length, 16);
const physical = (m, logical) => m.cellMap ? m.cellMap[logical] : logical;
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
  assert.deepEqual(m.defaults, {});
  const png = read(dir + 'atlas.png');
  assert.equal(sha(png), m.sha256['atlas.png']);
  assert.equal(sha(read(dir + 'portrait.png')), m.sha256['portrait.png']);
  const image = decode(png);
  assert.deepEqual([image.width, image.height], [m.columns * m.cell, m.rows * m.cell]);
  const distinct = new Set();
  const count = pack === 'starmoon' ? 226 : 175;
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
      for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
        const i = offset(a, point(x), point(y));
        const j = offset(b, point(mirror ? size - 1 - x : x), point(y));
        const aa = data[i + 3], ab = data[j + 3];
        let black = 0, white = 0;
        for (let k = 0; k < 3; k++) {
          const d = (data[i + k] * aa - data[j + k] * ab) / 255;
          black = Math.max(black, Math.abs(d));
          white = Math.max(white, Math.abs(d - aa + ab));
        }
        if (Math.min(black, white) >= 12) changed++;
      }
      return changed;
    }
    const result = Math.min(compare(false), compare(true));
    cache.set(key, result);
    return result;
  }
  for (const action of m.actions) {
    for (const t of action.frames) assert(physical(m, t) < count, 'blank or missing logical tile ' + t);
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
    if (event >= 1601) {
      assert.equal(f.support, 'none');
      assert.equal(f.flags & 0x100008, [1601, 1604].includes(event) ? 0 : 0x100008);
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
  if (event >= 1601) {
    const fresh = trial.inputs.filter(i => i.op === 'roam_scene' && i.data.op === 3);
    assert.deepEqual(fresh.slice(0, 3).map(i => i.at), param.due);
    assert.equal(Boolean(first.left), param.left);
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
  return { event, left: first.left, cells: [first.physical, second.physical], changed };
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

function key(row) {
  const { event, param } = row;
  let tag = '';
  if (event === 1014) tag = param.zone + '/' + param.rect;
  if (event === 1016) tag = param.via;
  if (event === 1018) tag = param.menu;
  if (event >= 1401 && event <= 1412) tag = param.line;
  return [event, row.frames[0].left, tag].join('/');
}

function check(book, records, size, clock) {
  const seen = new Set();
  const rows = [];
  const codes = new Set();
  for (const [line, record] of records.entries()) {
    assert.deepEqual([record.format, record.pack, record.size, record.clock, record.manifest, record.atlas],
      [1, book.pack, size, clock, book.manifest, book.m.sha256['atlas.png']]);
    assert.equal(record.core, '0.12.0');
    const { inputs, rows: cases } = record.trial;
    assert(inputs.length && cases.length);
    let at = 0;
    for (const input of inputs) {
      assert(Number.isSafeInteger(input.at) && input.at >= at);
      at = input.at;
    }
    for (const [index, row] of cases.entries()) {
      try {
        const result = verifyRow(book, record, row);
        rows.push({ line: line + 1, index, ...result });
        seen.add(key(row));
        codes.add(row.event);
      } catch (e) {
        e.message = [book.pack, size, clock, line + 1, row.name, e.message].join(' ');
        throw e;
      }
    }
  }
  assert.deepEqual(codes, new Set(wire.keys()));
  assert.deepEqual(seen, expected(book.m));
  return { required: seen.size, events: codes.size, rows };
}

// Reject in-memory mutations of real output. Never edit the source records.
function negatives(book, records) {
  const record = records[0];
  const original = record.trial.rows[0];
  const reject = mutate => {
    const row = structuredClone(original);
    mutate(row);
    assert.throws(() => verifyRow(book, record, row), assert.AssertionError);
  };
  reject(r => { r.frames[0].flags |= transition; });
  reject(r => { r.frames[0].ms = 0; });
  reject(r => { r.frames[0].physical++; });
  reject(r => { r.clip = 'pose.base'; });
  reject(r => {
    for (const f of r.frames) {
      f.tile = r.frames[0].tile;
      f.physical = r.frames[0].physical;
    }
  });
  const corrupt = (scene, mutate) => {
    const copy = structuredClone(records.find(r => r.trial.scene === scene));
    mutate(copy);
    assert.throws(() => check(book, [copy, ...records], record.size, record.clock), assert.AssertionError);
  };
  corrupt('entry', r => { r.pack = packs.find(p => p !== r.pack); });
  corrupt('B35', r => { r.trial.inputs.find(i => i.data?.idle === 1).data.idle = 2; });
  corrupt('B07', r => { r.trial.inputs.find(i => i.data?.op === 6).data.ticket_changed = false; });
  corrupt('touch', r => { r.trial.inputs.find(i => i.op === 'probe_commit').data.point = [0, 0]; });
  assert.throws(() => check(book, records.slice(1), record.size, record.clock), assert.AssertionError);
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
      if (size === 96 && clock === 'next') negatives(book, records);
      report[name] = { sha256: sha(raw), ...result };
      console.log(name, result.events, 'events,', result.required, 'required cases,', result.rows.length,
        'observations, min changed pixels', Math.min(...result.rows.map(row => row.changed)));
    }
  }
  if (cmd === 'atlas') return;
  const index = join(out, 'index.json');
  if (cmd !== 'verify') writeFileSync(index, JSON.stringify(report) + '\n', { flag: 'wx' });
  else assert.deepEqual(JSON.parse(readFileSync(index)), report);
  console.log('Checked both clocks, both sizes, both packs and 10 negative controls per pack.');
}

main(process.argv.slice(2));
