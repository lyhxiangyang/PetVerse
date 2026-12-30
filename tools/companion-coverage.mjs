// Companion v1 is an alternate path to existing events. Verify each
// continuous SINGLE session independently of Rust and of the old matrix.
// The last column of each tick is the operation AFTER its displayed view.
import assert from 'node:assert/strict';

const scenes = ['cross', 'pop', 'lift', 'demo', 'reply'];
const setup = [['chain', 1], ['ledge', 2, 0], ['enable', 7], ['roam', 1]];
const awake = 1704099600000;
const air = 0x8;
const join = 0x800;
const survey = 0x80000;
const flying = 0x100000;
const due = 0x200000;
const crossing = 0x400000;
const still = 0x7c0c0; // Pat, tap, perform, stand, sit, run and walk
const cadence = at => [16, 33, 50].find(i => i > at % 50) - at % 50;
const sum = ms => ms.reduce((total, t) => total + t, 0);
const close = (a, b) => assert(Math.abs(a - b) < 1e-7, a + ' vs ' + b);
const changes = values => values.filter((x, i) => i === 0 || x !== values[i - 1]);
const flipOf = left => Number(left);
const anchor = left => [left ? 0.45 : 0.55, 0.72];
const physical = (m, tile) => m.cellMap ? m.cellMap[tile] : tile;
const isBeat = event => event >= 1511 && event <= 1513;
const isCross = event => event >= 1711 && event <= 1714;
const natural = new Set([1000, 1001, 1003, 1004, 1006, 1008, 1117, 1120, 1126,
  1201, 1202, 1204, 1205, 1207, 1208, 1209, 1511, 1512, 1513, 1601, 1602, 1603,
  1704, 1711, 1712, 1713, 1714, 1901, 1902]);

function envelope(book, size, clock, record, scene, left) {
  const { ticks, rasters, ...fields } = record;
  const pair = scene === 'cross';
  const split = left ? 486 : 760;
  const width = pair || left ? 1000 : 400;
  const seed = scene === 'demo' || scene === 'reply' ? 15 : 4;
  assert.deepEqual(fields, {
    format: 1, api: 1, core: book.core, pack: book.pack, manifest: book.manifest, atlas: book.m.sha256['atlas.png'],
    size, clock, scene, left,
    fixture: { adopt: awake, open: awake, seed, rng: seed, energy: 90, mood: 85, play: 12, habit: 12,
      bounds: [0, 0, width, 720], sizeCommand: size === 104 ? 8 : 0 },
    windows: pair ? [['A', 32, 360, split, 685], ['B', split + 28, 360, 968, 685]] : []
  });
  assert(Array.isArray(ticks) && ticks.length > setup.length && Array.isArray(rasters));
  return { width, seed };
}

function vector(data, length) {
  assert(Array.isArray(data) && data.length === length);
  assert(data.every(x => Number.isSafeInteger(x) && x >= 0 && x <= 0xffffffff));
}

function flagsOf(f) {
  const { event, phase, bank, flags } = f;
  if (phase) return still | 1;
  if ([1602, 1603].includes(event)) return air | flying;
  if (event === 1713) return air | crossing;
  if ([1006, 1008].includes(event)) return air;
  const pose = [1000, 1001, 1704, 1711, 1712].includes(event);
  const hover = [1117, 1120, 1714].includes(event) ? 0 : 32;
  if (flags & join) assert(!isCross(event) && event !== 1704);
  if (flags & survey) assert([1000, 1001, 1601].includes(event));
  return still | Number(pose) | hover | (flags & (join | survey)) | ([3, 7].includes(bank) ? due : 0);
}

// Opaque values are anonymized in order of first observation. Equality
// must survive an entire phase. A retired value can never reappear.
function aliases() {
  const live = {};
  let next = 1;
  return (name, value) => {
    if (value && value !== live[name]) assert.equal(value, next++, name + ' reused or missing');
    live[name] = value;
  };
}

function frames(book, wire, record, width, seed) {
  const { ticks, rasters, size } = record;
  const { m } = book;
  const zones = Object.keys(m.zones).sort();
  const cells = new Set();
  const alias = aliases();
  let now = 0;
  const frames = ticks.map((row, index) => {
    assert(Array.isArray(row) && row.length === 9);
    const [at, dt, position, frame, support, play, ledge, life, op] = row;
    assert.equal(at, now);
    assert(Number.isSafeInteger(dt) && dt >= 0 && at + dt <= 300000);
    now += dt;
    assert.equal(dt === 0, index === ticks.length - 1 || op !== null);
    if (op !== null) assert(Array.isArray(op) && op.length && index < ticks.length - 1);
    assert(Array.isArray(position) && position.length === 3 && position.every(Number.isFinite));
    const [x, y, extent] = position;
    assert.equal(extent, size);
    assert(x >= 0 && x <= width - size && y >= 0 && y <= 720 - size);
    vector(frame, 15);
    vector(play, 5);
    vector(ledge, 5);
    vector(life, 12);
    const [action, tile, flip, next, mood, adopted, paused, reduced, cell, clip, flags, zone, event, reserved, stamp] = frame;
    const [token, phase, enabled, remaining, count] = play;
    const [route, bank, directions, contact, padding] = ledge;
    const [, , activity, curiosity, feeling, energy, calm, habit, mind, status, quiet, reward] = life;
    assert.equal(action, clip + 1);
    assert.equal(adopted, 1);
    assert(!(paused || reduced || reserved || padding || calm || status || quiet));
    assert(flip <= 1 && next > 0 && stamp > 0 && [0, 1, 2].includes(support));
    assert(life[0] === 1 && life[1] === 1 && mood === feeling && energy <= 100 && mind <= 2);
    assert(seed === 4 ? activity === 84 && curiosity === 91 : activity === 85 && curiosity === 77);
    assert.equal(enabled, index < 3 ? 0 : 7);
    assert.equal(!!token, !!phase);
    assert.equal(!!route, !!bank);
    assert(!phase || !bank);
    alias('stamp', stamp);
    alias('play', token);
    alias('ledge', route);
    if (op?.[0] === 'press') {
      assert(Number.isSafeInteger(op[5]) && op[5] > 0);
      alias('ticket', op[5]);
    } else if (op?.[0] === 'commit') alias('ticket', 0);
    if (!phase) assert(!remaining && !count);
    if (!bank) assert(!directions && !contact);
    assert(wire.has(event) && natural.has(event));
    const binding = m.events[wire.get(event)];
    const target = binding?.reaction ? m.reactions[binding.reaction].clip : binding;
    const a = m.actions[clip];
    assert(a && (Array.isArray(target) ? target.includes(a.id) : target === a.id), 'wrong direct binding ' + event);
    assert((flags & join ? m.transitions.path : a.frames).includes(tile), 'tile outside actual action');
    assert.equal(physical(m, tile), cell);
    assert.equal(zone, flags & join ? 0 : zones.indexOf(a.zones) + 1);
    cells.add(2 * cell + flip);
    const f = { at, dt, x, y, tile, flip, next, mood, cell, clip, flags, zone, event, stamp, support,
      token, phase, remaining, count, route, bank, directions, contact, energy, mind, habit, reward, op };
    assert.equal(flags, flagsOf(f), 'flags at ' + at);
    return f;
  });
  const expected = [...cells].sort((a, b) => a - b).map(key => {
    const cell = key >> 1, flip = key & 1;
    return [cell, flip, book.raster(size, cell, flip).sha];
  });
  assert.deepEqual(rasters, expected);
  assert.deepEqual(frames.slice(0, 4).map(f => f.op), setup);
  assert(frames.slice(0, 5).every(f => f.at === 0 && f.event === 1000 && !f.support && f.y === 720 - size &&
    f.energy === 90 && f.mind === 1 && f.flip === 1 && f.stamp === 1));
  return frames;
}

function visual(book, size, f, age, end) {
  // A held rebound lasts to the next beat, even beyond the source clip.
  const action = book.m.actions[f.clip];
  let i = 0, cut = action.ms[0];
  while (i + 1 < action.frames.length && age >= cut) cut += action.ms[++i];
  assert(age >= 0 && f.at < end);
  assert.equal(f.tile, action.frames[i], action.id + ' at ' + age);
  const wait = Math.min(end - f.at, i + 1 < action.frames.length ? cut - age : Infinity);
  if (f.event === 1713) assert.equal(f.next, Math.min(16, wait, age < cut ? cut - age : Infinity));
  else if (f.event === 1714 && age < 183) assert.equal(f.next, Math.min(wait, 183 - age));
  else assert.equal(f.next, wait);
  if (i > 0) {
    const a = physical(book.m, action.frames[i - 1]);
    assert(book.change(size, a, f.cell) > 0, 'no visible change on both backgrounds');
  }
}

function checkInk(book, size) {
  const base = book.m.actions.find(a => a.id === book.m.events['pose.base']);
  for (const tile of new Set(base.frames)) for (const flip of [0, 1]) {
    const cell = physical(book.m, tile);
    const pixels = book.raster(size, cell, flip).pixels;
    const [u, v] = anchor(flip);
    const x = Math.floor((flip ? 1 - u : u) * 256);
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
      assert(book.alpha(cell, x + dx, Math.floor(v * 256) + dy) > 240);
    }
    for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
      if (Math.hypot(x + 0.5 - u * size, y + 0.5 - v * size) <= 10) {
        assert(pixels[(y * size + x) * 4 + 3] >= 8, 'unsupported anchor');
      }
    }
  }
}

function checkReward(f, since) {
  const earned = since !== undefined;
  assert.equal(f.mood, earned ? 90 : 85);
  assert.equal(f.habit, earned ? 13 : 12);
  assert.equal(f.reward, earned ? Math.max(0, 5000 - (f.at - since)) : 0);
}

// For an accepted beat the count, token, stamp and deadline move
// together. For a pending press only the ticket changes.
function groupsBy(samples, key) {
  const groups = [];
  for (const f of samples) {
    if (!groups.length || key(groups.at(-1)[0]) !== key(f)) groups.push([]);
    groups.at(-1).push(f);
  }
  return groups;
}

// One Play selection consumes one turn, including when two consecutive
// turns have the same event code. Group by the actual action as well.
const playCodes = [1202, 1204, 1207, 1208];
export function verifyPlays(book, wire, samples, seed, slack, stand = false) {
  const { m } = book;
  const slots = playCodes.flatMap(event => [m.events[wire.get(event)]].flat().map(id =>
    [event, m.actions.findIndex(a => a.id === id) + 1]));
  const star = book.pack === 'starmoon';
  assert.deepEqual(slots, star ? [[1202, 10], [1204, 19], [1207, 24], [1208, 25]]
    : m.version === '1.5.0' ? [[1202, 30], [1204, 33], [1207, 67], [1208, 8]]
      : [[1202, 30], [1202, 27], [1204, 33], [1207, 67], [1208, 8], [1208, 32]]);
  const groups = groupsBy(samples, f => f.event + '/' + f.clip);
  const turns = [];
  for (const [i, group] of groups.entries()) {
    const f = group[0];
    if (!playCodes.includes(f.event)) continue;
    assert(i > 0 && i + 1 < groups.length, 'truncated Play');
    const from = groups[i - 1].at(-1);
    const after = groups[i + 1][0];
    const action = f.clip + 1;
    assert.deepEqual([f.event, action], slots[(seed + 1 + turns.length) % slots.length], 'Play rotation');
    assert(stand ? from.event === 1002 : [1000, 1001].includes(from.event));
    assert.equal(after.event, 1000, 'missing natural return');
    assert.equal(after.clip, m.actions.findIndex(a => a.id === m.events['pose.base']));
    const a = m.actions[f.clip];
    const path = star ? ({ 19: [207, 208, 209, 210], 24: [], 25: [209], 10: [207, 208] })[action]
      : stand ? [0, 3, 4, 5] : [];
    const lead = path.map((_, j) => Math.ceil((j + 1) * 1000 / a.autoJoin.fps));
    let total = 0;
    const beats = a.frames.map((_, j) => a.ms ? (total += a.ms[j]) : Math.ceil((j + 1) * 1000 / a.fps));
    // Transitions consume the beginning of the first beat. They do not
    // shift the clip's deadline, even when the same tile recurs later.
    const start = f.at + f.next - (lead[0] ?? beats[0]);
    const end = start + beats.at(-1);
    assert(start > from.at && f.at - start >= 0 && f.at - start <= slack);
    assert(after.at >= end && after.at - end <= slack, 'Play duration');
    const visited = [];
    let first;
    for (const sample of group) {
      const age = sample.at - start;
      const j = lead.findIndex(cut => cut > age);
      const k = beats.findIndex(cut => cut > age);
      assert(k >= 0, 'overlong Play');
      assert.equal(!!(sample.flags & join), j >= 0, 'wrong join');
      assert.equal(sample.tile, j >= 0 ? path[j] : a.frames[k], a.id + ' beat at ' + age);
      assert.equal(sample.next, (j >= 0 ? lead[j] : beats[k]) - age, a.id + ' next_ms at ' + age);
      assert.equal(sample.cell, physical(m, sample.tile));
      assert.equal(sample.flip, f.flip);
      assert.equal(sample.x, from.x);
      assert.equal(sample.y, from.y);
      assert.equal(sample.support, from.support);
      if (j < 0) first ??= sample.at;
      visited.push(j < 0 ? k : j - path.length);
    }
    assert.deepEqual(changes(visited), [...path.map((_, j) => j - path.length), ...a.frames.keys()],
      a.id + ' skipped or reordered beat');
    assert(first - start >= (lead.at(-1) ?? 0) && first - start < beats[0]);
    turns.push({ from: from.event, event: f.event, action, start, first, end, returned: after.at });
  }
  return turns;
}

function performance(book, record, group, start, beats, end) {
  const { size, clock } = record;
  const slack = clock === 'next' ? 0 : 16;
  const starts = [];
  const cells = [new Set(), new Set(), new Set()];
  for (const f of group) {
    const n = beats.filter(at => at <= f.at - start).length;
    assert.equal(f.count, n);
    if (!n) {
      assert.equal(f.event, 1000);
      continue;
    }
    const at = start + beats[n - 1];
    const until = n < 3 ? start + beats[n] : end;
    assert.equal(f.event, 1510 + n);
    if (!cells[n - 1].size) {
      assert(f.at - at <= slack);
      starts.push(f.at);
    }
    if (f.dt) cells[n - 1].add(f.cell);
    visual(book, size, f, f.at - at, until);
  }
  assert.deepEqual(cells.map(set => set.size), [2, 2, 2]);
  return starts;
}

function ground(book, record, samples) {
  const { pack, scene, left, size, clock } = record;
  const bubble = scene === 'lift' || scene === 'pop';
  const help = scene === 'lift' || scene === 'reply';
  const slack = clock === 'next' ? 0 : 16;
  // Calibrated first opportunity of these published seeds and bounds.
  const first = bubble ? 50367 : pack === 'starmoon' ? 51848 : book.core === '0.16.0' ? 67146 : 83067;
  const invite = first + (bubble ? 0 : 1120);
  const deadline = invite + (bubble ? 4000 : 4500);
  const down = deadline - 1;
  const confirm = down + 600 + 500;
  const releases = scene === 'reply' ? [240, 540, 860].map(t => t + confirm) : [];
  const holds = left ? [30, 40, 60] : [90, 100, 120];
  const times = help ? [[down - 80, down + 600, confirm],
    ...releases.map((t, i) => [t - holds[i], t, t])] : [];
  const inputs = samples.filter(f => ['press', 'up', 'commit'].includes(f.op?.[0]));
  assert.equal(inputs.length, times.length * 3);
  for (const [index, action] of times.entries()) {
    const [press, up, commit] = inputs.slice(index * 3);
    assert.deepEqual([press.at, up.at, commit.at], action);
    const ticket = press.op[5];
    assert.deepEqual(press.op, ['press', press.token, index ? 0 : 500, anchor(left), index ? 0 : 80, ticket]);
    assert.deepEqual(up.op, ['up', ticket]);
    assert.deepEqual(commit.op, ['commit', ticket, 0]);
    assert.equal(index ? press.phase : press.remaining, index ? 8 : 81);
    assert.equal(up.token, commit.token);
    assert.equal(commit.phase, index ? 8 : bubble ? 2 : 7);
    if (index) assert.equal(press.token, up.token);
    if (!index) assert.equal(samples[samples.indexOf(press) + 1].dt, 80);
  }
  const groups = groupsBy(samples, f => f.token);
  const phases = { pop: [0, 1, 4, 0], lift: [0, 1, 2, 3, 0], demo: [0, 5, 6, 0],
    reply: [0, 5, 6, 7, 8, 8, 8, 9, 0] };
  assert.deepEqual(groups.map(g => g[0].phase), phases[scene]);
  const opening = groups[1][0];
  assert(opening.at >= first && opening.at <= first + slack && opening.energy >= 40 && opening.mind !== 2);
  assert.equal(new Set(groups.map(g => g[0].stamp)).size, groups.length);
  const enter = groups.at(-1)[0];
  const goal = bubble ? help ? 1901 : 1902 : null;
  const outcome = help ? confirm : deadline;
  const ending = bubble ? outcome + sum(book.m.actions[groups.at(-2)[0].clip].ms)
    : help ? releases[2] + 1100 : deadline;
  assert(enter.at >= ending && enter.at <= ending + (scene === 'reply' ? slack : 0));
  assert.equal(samples.at(-1).at, enter.at + 500);
  const details = { first: opening.at, invite, deadline, inputs: times, end: enter.at };
  let credited;
  let listen = 0;
  for (const group of groups) {
    const begin = group[0];
    const phase = begin.phase;
    const last = group.at(-1);
    let expires;
    if (phase === 5) {
      expires = invite;
      details.demo = performance(book, record, group, first, [0, 420, 960], invite);
    } else if (phase === 1 || phase === 6) {
      expires = deadline;
      assert(begin.at >= invite && begin.at <= invite + slack);
      if (help) assert.equal(last.op?.[0], 'press');
      else assert.equal(last.at + last.dt, deadline);
    } else if (phase === 2 || phase === 7) {
      assert.equal(begin.at, down - 80);
      expires = begin.at + 1250;
      assert.equal(last.at, confirm);
      assert.equal(last.remaining, 70);
    } else if (phase === 8) {
      assert.equal(begin.at, listen ? releases[listen - 1] : confirm);
      expires = begin.at + (listen ? 1501 : 3000);
      assert.equal(last.at, releases[listen]);
      assert(group.every(f => f.count === listen));
      listen++;
    } else if (phase === 9) {
      credited = releases[2];
      assert.equal(begin.at, credited);
      expires = ending;
      const gaps = releases.slice(1).map((at, i) => at - releases[i]);
      details.reply = performance(book, record, group, credited, [300, 300 + gaps[0], 300 + sum(gaps)], ending);
    } else if (phase === 3 || phase === 4) {
      if (help) credited = confirm;
      expires = ending;
      assert.equal(begin.at, outcome);
      assert.equal(last.at + last.dt, ending);
      assert.deepEqual(changes(group.map(f => f.tile)), book.m.actions[begin.clip].frames);
    }
    for (const f of group) {
      assert.equal(f.phase, phase);
      assert(!f.bank && !f.support && !isCross(f.event));
      checkReward(f, credited);
      if (!phase) {
        assert(!isBeat(f.event) && f.event < 1600);
        if (f.at >= enter.at) assert.equal(f.event, 1000);
        continue;
      }
      assert.equal(f.stamp, begin.stamp);
      assert.equal(f.flip, flipOf(left));
      assert.equal(f.x, opening.x);
      assert.equal(f.y, 720 - size);
      assert.equal(f.at + f.remaining, expires);
      assert(f.remaining > 0 && f.next <= f.remaining);
      if (phase === 5 || phase === 9) continue;
      if (phase !== 8) assert.equal(f.count, 0);
      if (phase === 3 || phase === 4) {
        assert.equal(f.event, goal);
        visual(book, size, f, f.at - outcome, ending);
      } else {
        assert.equal(f.event, 1000);
        if (phase === 1 || phase === 6 || phase === 8) assert(f.next <= 50);
      }
    }
  }
  return { details, boundaries: [...times.flat(), deadline, ending, enter.at + 500].filter(t =>
    !(help && t === deadline) && !(scene === 'reply' && t === ending)) };
}

function across(book, record, samples) {
  const { size, left, clock, windows } = record;
  const slack = clock === 'next' ? 0 : 16;
  const source = left ? 2 : 1, dest = left ? 1 : 2;
  const marks = [1601, 1602, 1603, 1117, 1711, 1712, 1713, 1714, 1704, 1006, 1008, 1120];
  const runs = groupsBy(samples, f => f.event).filter(g => marks.includes(g[0].event));
  assert.deepEqual(runs.map(g => g[0].event), marks);
  const [, ascent, descent, arrival, point, ready, flight, land, , depart, , floor] = runs;
  const groups = groupsBy(samples, f => f.bank);
  assert.deepEqual(groups.map(g => g[0].bank), [0, 6, 7, 2, 3, 4, 0]);
  assert.deepEqual(changes(samples.map(f => f.support)), [0, source, 0, dest, 0]);
  const first = arrival[0].at;
  const launch = flight[0].at;
  const touch = launch + 490;
  const end = floor[0].at + 500;
  assert.equal(samples.at(-1).at, end);
  assert.equal(samples.at(-1).event, 1000);
  assert.deepEqual(changes(samples.map(f => f.stamp)), [1, 2, 3, 5, 7, 9]);
  assert.equal(point[0].at - first, 1400);
  assert(land[0].at >= touch && land[0].at <= touch + slack);
  const settled = land.at(-1).at + land.at(-1).dt;
  assert(settled >= touch + 350 && settled <= touch + 350 + slack);
  assert(depart[0].at >= touch + 35000 && depart[0].at <= touch + 85000);
  assert.equal(floor[0].y, 720 - size);
  assert(ascent.at(-1).y < ascent[0].y && descent.at(-1).y > descent[0].y);
  const y = 360 - size * book.m.baseline / book.m.cell;
  const body = size * 5 / 6;
  const gap = windows[0][3];
  const from = left ? gap + 28 + 0.59 * body : gap - 0.59 * body;
  const to = left ? gap - 0.59 * body : gap + 28 + 0.59 * body;
  for (const f of samples) {
    checkReward(f);
    assert(!f.phase && !isBeat(f.event) && f.event < 1800);
    if (f.support) {
      close(f.y, y);
      const [, l, , r] = windows[f.support - 1];
      const center = f.x + size / 2;
      assert(center >= l && center <= r);
    } else if (!(f.flags & air)) close(f.y, 720 - size);
    if (f.at < first || f.at > floor[0].at) assert.equal(f.support, 0);
    if (f.at > first && f.at < launch) assert.equal(f.support, source);
    if (f.at > touch && f.at < depart[0].at) assert.equal(f.support, dest);
    if (!isCross(f.event)) assert(!f.bank);
  }
  for (const [group, phase, duration] of [[point, 6, 480], [ready, 2, 420]]) {
    const start = group[0], check = group.at(-1);
    assert(start.energy >= 45 && start.mind !== 2);
    assert.equal(group.filter(f => f.bank === phase + 1).length, 1);
    assert.equal(check.bank, phase + 1);
    assert.deepEqual(check.op, ['ledge', 10, start.route]);
    const age = check.at - start.at;
    assert(age >= duration && age <= duration + slack);
    for (const f of group) {
      assert.equal(f.bank, f === check ? phase + 1 : phase);
      assert.equal(f.route, start.route);
      assert.equal(f.stamp, start.stamp);
      close(f.x + size / 2, from);
      assert.equal(f.support, source);
      assert.equal(f.contact, f.bank === 6 ? start.at + duration - f.at : 0);
      visual(book, size, f, f.at - start.at, start.at + duration + (f === check ? 151 : 0));
    }
  }
  assert.equal(ready[0].at, point.at(-1).at);
  assert.equal(launch, ready.at(-1).at);
  assert.equal(flight[0].contact, 490);
  for (const group of [point, ready, flight, land]) {
    const first = group[0];
    assert.deepEqual(changes(group.filter(f => f.dt).map(f => f.tile)), book.m.actions[first.clip].frames);
    for (const f of group) {
      assert.equal(f.flip, flipOf(left));
      assert.equal(f.zone, 0);
      if (group !== land) assert.equal(f.directions, left ? 1 : 2);
    }
  }
  for (const f of flight) {
    assert.equal(f.route, flight[0].route);
    assert.equal(f.contact, touch - f.at);
    assert.equal(f.support, 0);
    const t = (f.at - launch) / 1000;
    close(f.x + size / 2, from + (to - from) * t / (Math.sqrt(24) / 10));
    close(f.y, y + body * (10 * t * t - Math.sqrt(24) * t));
    visual(book, size, f, f.at - launch, touch);
  }
  for (const f of land) {
    assert.equal(f.support, dest);
    close(f.x + size / 2, to);
    visual(book, size, f, f.at - touch, touch + 350);
  }
  return {
    details: { first, point: point[0].at, verify: [ready[0].at, launch], land: land[0].at, settled,
      leave: depart[0].at, floor: floor[0].at, end },
    boundaries: [end]
  };
}

// Reconstruct host requests instead of accepting a list of successful
// replies. No menu, drag, private phase assignment or hidden time skip.
function schedule(record, samples, boundaries) {
  let sampleAt = 0, fresh = 0;
  const surveys = [];
  const pair = record.scene === 'cross';
  const airCalls = [];
  const prefix = 4;
  for (let i = prefix; i < samples.length - 1; i++) {
    const f = samples[i], next = samples[i + 1];
    const { at, op, flags, dt } = f;
    if (flags & survey) {
      assert.deepEqual(op, ['roam', 3]);
      assert(!(next.flags & survey));
      fresh = at;
      surveys.push(at);
      continue;
    }
    if (flags & due) {
      assert.deepEqual(op, ['ledge', 10, f.route]);
      assert([7, 3].includes(f.bank) && next.route && next.route !== f.route);
      sampleAt = at + 200;
      fresh = at;
      continue;
    }
    if (f.support && at >= sampleAt) {
      assert.deepEqual(op, ['ledge', 5, 0]);
      sampleAt = at + 200;
      continue;
    }
    if (op && ['press', 'up', 'commit'].includes(op[0])) {
      assert(!pair && f.phase > 0);
      continue;
    }
    if (op) {
      assert(pair && (flags & air) && next.dt > 0);
      const age = at + next.dt - fresh;
      if (flags & crossing) {
        assert(age >= 80 || next.dt >= f.contact);
        assert.deepEqual(op, ['ledge', 11, f.route]);
        airCalls.push(at);
      } else if (flags & flying) {
        assert(age >= 80);
        assert.deepEqual(op, ['roam', 3]);
      } else {
        assert(age >= 100);
        assert.deepEqual(op, ['windows']);
      }
      assert.equal(f.event, next.event);
      assert.equal(f.contact, next.contact);
      fresh = at;
      continue;
    }
    if (flags & air) {
      assert(at + dt - fresh < ((flags & (flying | crossing)) ? 80 : 100));
      if (flags & crossing && dt >= f.contact) assert.deepEqual(samples[i - 1].op, ['ledge', 11, f.route]);
    }
    const prior = samples[i - 1].op;
    if (prior?.[0] === 'press' && prior[4]) {
      assert.equal(dt, 80);
      continue;
    }
    const draw = record.clock === 'next' ? f.next : cadence(at);
    const deadline = Math.min(...boundaries.filter(t => t > at), f.support ? sampleAt : Infinity);
    assert.equal(dt, Math.min(draw, deadline - at), 'wake at ' + at);
  }
  const secondSurvey = record.fixture.seed === 15 && record.pack === 'qingya';
  assert.equal(surveys.length, pair ? 3 : secondSurvey ? 2 : 1);
  if (secondSurvey) assert.equal(surveys[1] - surveys[0], 30000);
  assert.equal(surveys[0], record.fixture.seed === 4 ? 25900 : 27300);
  if (pair) {
    const slack = record.clock === 'next' ? 0 : 16;
    for (const [i, ms] of [350, 620].entries()) {
      const dt = surveys[i + 1] - surveys[i];
      assert(dt >= ms && dt <= ms + slack);
    }
    assert(airCalls.length >= 6);
  }
  return { surveys, airCalls };
}

function verify(book, wire, size, clock, record, scene, left) {
  const { width, seed } = envelope(book, size, clock, record, scene, left);
  const samples = frames(book, wire, record, width, seed);
  const plays = verifyPlays(book, wire, samples, seed, clock === 'next' ? 0 : 16);
  const expected = scene === 'cross' ? 4 : seed === 15 && book.pack === 'qingya' ? 3 : 2;
  assert.equal(plays.length, expected);
  assert.equal(plays[0].start, 3000);
  const { details, boundaries } = scene === 'cross' ? across(book, record, samples) : ground(book, record, samples);
  const calls = schedule(record, samples, boundaries);
  return { scene, left, seed, ...details, ...calls, draws: samples.filter(f => f.dt).length,
    cells: record.rasters.length, events: changes(samples.map(f => f.event)) };
}

// Both sessions begin with the same seed and bounds. The first difference
// allowed is a shorter wake to observe D-81 in the participating session.
function sameOpening(alone, helped) {
  const i = helped.findIndex(t => t[8]?.[0] === 'press') - 1;
  assert(i > 0 && i < alone.length && helped[i][1] <= alone[i][1]);
  assert.deepEqual(helped.slice(0, i), alone.slice(0, i));
  assert.deepEqual(helped[i].with(1, alone[i][1]), alone[i]);
}

// Mutate a copy only. Each case must reach a deliberate assertion in the
// verifier, even if all checksums in the index would be recomputed.
function negatives(records, check) {
  const rejected = [];
  function reject(name, index, edit) {
    const source = records[index];
    const r = { ...source, ticks: source.ticks.slice(), rasters: source.rasters.slice() };
    edit(r);
    assert.throws(() => check(r, index), assert.AssertionError, name);
    rejected.push(name);
  }
  function change(name, index, match, edit) {
    reject(name, index, r => {
      const i = r.ticks.findIndex(match);
      assert(i >= 0, name);
      const copy = structuredClone(r.ticks[i]);
      edit(copy, r.ticks, i);
      assert.notDeepEqual(copy, r.ticks[i], name);
      r.ticks[i] = copy;
    });
  }
  const event = id => t => t[3][12] === id;
  const phase = id => t => t[5][1] === id;
  const press = t => t[8]?.[0] === 'press';
  reject('hidden pre-roll', 1, r => { r.start = 1; });
  reject('wrong version', 0, r => { r.core = '0.15.0'; });
  reject('other seed', 4, r => { r.fixture = { ...r.fixture, seed: 4 }; });
  reject('other atlas', 6, r => { r.atlas = r.manifest; });
  reject('copied image', 3, r => { r.rasters[0] = r.rasters[0].with(2, r.rasters[1][2]); });
  reject('spliced sessions', 1, r => {
    const at = r.ticks.pop()[0];
    r.ticks.push(...records[3].ticks.map(t => t.with(0, t[0] + at)));
  });
  reject('truncated before return', 0, r => { r.ticks.length = r.ticks.findIndex(event(1006)); });
  reject('no press', 2, r => { r.ticks.splice(r.ticks.findIndex(press), 1); });
  change('no enable', 3, t => t[8]?.[0] === 'enable', t => { t[8][1] = 0; });
  change('menu direction', 0, event(1711), t => { t[8] = ['ledge', 7, 0]; });
  change('wrong direction', 5, event(1711), t => { t[6][2] = 2; });
  change('point duration', 0, event(1711), t => { t[6][3]--; });
  change('no point verify', 0, t => t[6][1] === 7, t => { t[8] = ['ledge', 5, 0]; });
  change('stale ready verify', 5, t => t[6][1] === 3, (t, rows) => {
    t[8][2] = rows.find(event(1711))[6][0];
  });
  change('no air refresh', 0, t => t[8]?.[1] === 11, t => { t[8] = ['windows']; });
  change('displaced flight', 5, event(1713), t => { t[2][0]++; });
  change('wrong shore', 0, event(1714), t => { t[4] = 1; });
  change('manual quiet', 5, event(1714), t => { t[7][10] = 300350; });
  change('stale stamp', 2, press, t => { t[3][14] = 1; });
  change('wrong facing', 7, press, t => { t[8][3][0] = 0.55; });
  change('wrong debt', 2, press, t => { t[8][4] = 81; });
  change('held too long', 9, phase(7), t => { t[5][3]++; });
  change('paid at press', 2, phase(2), t => { t[7][11] = 5000; });
  change('wrong physical', 6, phase(4), t => { t[3][8]++; });
  change('false lift', 1, phase(4), t => { t[5][1] = 3; });
  change('skipped demo', 8, event(1512), t => { t[5][4] = 3; });
  change('listening extended', 4, phase(8), t => { t[5][3]++; });
  change('replayed ticket', 9, t => phase(8)(t) && press(t), (t, rows) => { t[8][5] = rows.find(press)[8][5]; });
  change('missed release', 4, t => phase(8)(t) && t[8]?.[0] === 'up', t => { t[8][1]++; });
  change('wrong rebound', 4, t => phase(9)(t) && event(1513)(t), (t, rows) => {
    const other = rows.find(r => event(1513)(r) && r[3][1] !== t[3][1]);
    for (const i of [1, 8]) t[3][i] = other[3][i];
  });
  change('wrong next wake', 9, t => phase(9)(t) && event(1511)(t), t => { t[3][3]++; });
  change('extra frame field', 2, phase(3), t => { t[3].push(0); });
  return rejected;
}

export function checkCompanion(book, wire, size, clock, data) {
  const raw = data.toString('utf8');
  assert(raw.endsWith('\n'));
  const records = raw.slice(0, -1).split('\n').map(line => JSON.parse(line));
  const expected = [false, true].flatMap(left => scenes.map(scene => [scene, left]));
  assert.deepEqual(records.map(r => [r.scene, r.left]), expected);
  checkInk(book, size);
  const trials = records.map((record, index) => {
    try {
      return verify(book, wire, size, clock, record, ...expected[index]);
    } catch (error) {
      error.stack = [book.pack, size, clock, index + 1, ...expected[index]].join(' ') + '\n' + error.stack;
      throw error;
    }
  });
  for (const i of [2, 4, 7, 9]) sameOpening(records[i - 1].ticks, records[i].ticks);
  const rejected = negatives(records, (r, i) => verify(book, wire, size, clock, r, ...expected[i]));
  return { api: 1, trials, rejected };
}
