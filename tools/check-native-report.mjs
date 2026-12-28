import assert from 'node:assert/strict';
import { existsSync, globSync, readdirSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { decode } from '../assets/tools/png.mjs';

const read = file => JSON.parse(readFileSync(file, 'utf8'));
const range = (start, end) => Array.from({ length: end - start }, (_, i) => i + start);
const unique = values => [...new Set(values)].sort((a, b) => a - b);
const reduced = action => action.reduced ?? action.frames[0];
const frames = actions => unique(actions.flatMap(a => [...a.frames, reduced(a)]));
// PV_BUBBLE_* values start at 1. The evidence file names use the manifest names.
const bubbleNames = ['cloud', 'ears', 'night', 'note', 'burst', 'mist'];
const replyGroups = ['greet', 'affection', 'joke'];

function fields(actual, expected, prefix = '') {
  for (const [key, value] of Object.entries(expected)) assert.deepEqual(actual[key], value, prefix + key);
}

function readReport(file) {
  const report = read(file);
  const retired = /chase|tease|wave|stalk|^miss|play_?round|repeat_?play|pointer|cursor|mouse_?(reads|samples)/i;
  for (const key of Object.keys(report)) {
    if (key !== 'pointer_delay_ms') assert.doesNotMatch(key, retired, `${file}: retired evidence ${key}`);
  }
  return report;
}

// Only the fixture checks below depend on a particular set of actions or menu items.
function pack(file) {
  const m = read(file);
  assert.equal(m.schema, 3);
  const clips = new Map(m.actions.map(a => [a.id, a]));
  assert.equal(clips.size, m.actions.length, 'duplicate clip');
  const clip = id => {
    assert.ok(clips.has(id), `unknown clip ${id}`);
    return clips.get(id);
  };
  const event = key => clip(m.events[key]);
  for (const id of Object.values(m.events)) clip(id);
  const resolve = entry => {
    assert.equal(['invite', 'clip', 'event'].filter(key => key in entry).length, 1);
    if (entry.invite) return event('invite.offer');
    return entry.clip ? clip(entry.clip) : event(entry.event);
  };
  const manual = (m.manual ?? []).map(resolve);
  const autonomy = (m.autonomy ?? []).map(resolve);
  const count = m.columns * m.rows;
  assert.ok(Number.isInteger(count) && count > 0 && count <= 4096, 'physical tile count');
  const map = m.cellMap ?? range(0, count);
  for (const tile of map) assert.ok(Number.isInteger(tile) && tile >= 0 && tile < count, 'physical tile');
  const physical = tile => {
    assert.ok(Number.isInteger(tile) && tile >= 0 && tile < map.length, 'logical tile');
    return map[tile];
  };
  for (const action of m.actions) {
    assert.ok(Array.isArray(action.frames) && action.frames.length, action.id);
    if ('reduced' in action) physical(action.reduced);
  }
  const actionFrames = frames(m.actions);
  const transitions = unique(m.transitions?.path ?? []);
  const used = unique([...actionFrames, ...transitions].map(physical));
  return { m, event, resolve, manual, autonomy, physical, used, actionFrames, transitions };
}

function starmoon() {
  const { m, event, manual, autonomy, used, actionFrames, transitions } = pack('assets/starmoon/manifest.json');
  fields(m, {
    id: 'H.starmoon', version: '0.8.0', displayName: '星月龙猫', defaultName: '星月',
    cell: 256, columns: 11, rows: 19, baseline: 250, facing: 'right', hit: 'alpha',
    reunion: { calm: 'idle.yawn', play: 'h.flutter' },
  });
  assert.deepEqual(m.autonomy.map(a => a.category),
    ['idle', 'play', 'rest', 'play', 'idle', 'rest', 'play', 'play', 'idle'], 'autonomy categories');
  const codes = unique(m.actions.map(a => a.legacyAction));
  assert.deepEqual(codes, [...range(1, 20), ...range(21, 27)]);
  assert.deepEqual(m.actions.map(a => a.legacyAction), codes.flatMap(code => code === 21 ? [21, 21] : [code]));
  // 21 covers the invitation and its answer. Landing references 46 only in reduced mode.
  const starts = [0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95, 103,
    111, 119, 127, 135, 147, 159, 171, 183, 195, 207];
  const byCode = code => m.actions.filter(a => a.legacyAction === code);
  codes.forEach((code, i) => assert.deepEqual(frames(byCode(code)), range(starts[i], starts[i + 1]), `action ${code}`));
  assert.deepEqual(byCode(21), [event('invite.offer'), event('invite.hit')]);
  assert.deepEqual([event('invite.offer').id, event('invite.hit').id], ['touch.highfive', 'touch.answer']);
  assert.deepEqual(actionFrames, range(0, 207));
  assert.deepEqual(m.transitions.path, [210, 209, 208, 207, 211, 212, 213, 214]);
  assert.deepEqual(used, range(0, 209));
  const expected = range(0, used.length);
  expected.splice(46, 0, 0);
  for (const index of [146, 158, 170, 182, 194]) expected.splice(index, 0, 94);
  assert.deepEqual(m.cellMap, expected);

  assert.deepEqual(m.manual.map(item => item.label), ['击掌', '洗脸', '伸懒腰', '打滚', '扇翅膀', '星星喷嚏']);
  assert.deepEqual(m.manual.map(item => item.legacyEvent), range(21, 27));
  assert.deepEqual(manual.map(a => a.legacyAction), m.manual.map(item => item.legacyEvent));
  assert.equal(m.manual[0].invite, true);
  const shows = frames([...manual, event('invite.hit')]);
  const automatic = autonomy.filter(a => manual.includes(a)).map(a => a.legacyAction);
  assert.deepEqual(automatic, range(22, 27));
  const live = ['touch.paw', 'pose.sit', 'pose.loaf', 'hover.greet', 'travel.run'].map(event);
  const pounce = autonomy.find(a => a.id === 'h.pounce');
  assert.equal(pounce?.legacyAction, 19);
  assert.deepEqual(live.map(a => a.legacyAction), [2, 15, 16, 17, 18]);
  const groups = replyGroups.map(group => m.replies[group]);
  const replies = groups.map(group => group.length);
  assert.deepEqual(replies, [4, 4, 4]);
  const bubbles = {
    welcome: bubbleNames.indexOf(m.welcomeBubble) + 1,
    replies: groups.map(group => group.map(line => bubbleNames.indexOf(line.bubble) + 1)),
  };
  assert.deepEqual(bubbles, { welcome: 1, replies: [[1, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]] }, 'starmoon bubbles');
  return { codes, actionFrames, transitions, used, shows, manual, automatic, replies, bubbles, proactive: proactiveLines(m),
    live: frames([...live, pounce]), swats: frames([event('touch.paw')]) };
}

// Audit this release's fixture independently of the host's totals. The ID, not
// array position, associates a sentence and its optional response with a PNG.
export function proactiveLines(m) {
  const library = m.proactive;
  assert.equal(library?.version, 1, 'manifest proactive.version');
  assert.ok(Array.isArray(library.lines) && library.lines.length === 36, 'manifest proactive.lines');
  const byId = new Map(library.lines.map(line => [line?.id, line]));
  const lines = [];
  const examples = ['B03', 'B07', 'B13', 'B19', 'B26', 'B33'];
  const topics = ['daily', 'affection', 'night', 'secret', 'surprise', 'quiet'];
  const clips = {
    B07: 'touch.pat', B08: 'idle.wash', B09: 'h.flutter', B11: 'touch.pat',
    B19: 'h.starplay', B20: 'idle.look', B21: 'touch.swat', B22: 'touch.hover', B23: 'idle.rest',
    B25: 'h.sneeze', B26: 'h.starplay', B27: 'h.flutter', B28: 'h.pounce', B29: 'play.roll',
    B30: 'idle.wash', B35: 'idle.yawn',
  };
  const texts = new Set();
  for (const n of range(1, 37)) {
    const id = 'B' + String(n).padStart(2, '0');
    const line = byId.get(id);
    assert.ok(line, `manifest missing ${id}`);
    lines.push(line);
    const style = Math.floor((n - 1) / 6), topic = n >= 35 ? 'break' : topics[style];
    const when = ['night', 'break'].includes(topic) ? topic :
      ({ B01: 'evening', B02: 'morning', B34: 'evening' })[id] ?? 'settled';
    const minDay = ({ B25: 91, B27: 366, B29: 91, B30: 366 })[id] ?? 1;
    fields(line, { bubble: bubbleNames[style], topic, when, minDay,
      example: examples.includes(id) ? true : undefined }, `manifest ${id}.`);
    const checkText = (value, key) => {
      assert.ok(typeof value === 'string' && value.trim().length > 0, `manifest ${id}.${key}`);
    };
    checkText(line.text, 'text');
    texts.add(line.text);
    assert.equal('invite' in line, id in clips, `manifest ${id}.invite`);
    if (!(id in clips)) continue;
    const invite = line.invite;
    assert.equal(invite?.clip, clips[id], `manifest ${id}.invite.clip`);
    for (const key of ['accept', 'later', 'reply']) checkText(invite[key], 'invite.' + key);
    assert.notEqual(invite.accept, invite.later, `manifest ${id} buttons`);
    texts.add(invite.reply);
    const action = m.actions.find(a => a.id === invite.clip);
    assert.equal(action?.loop, false, `manifest ${id} non-looping clip`);
    const duration = action.ms ? action.ms.reduce((sum, t) => sum + t, 0) :
      Math.ceil(action.frames.length * 1000 / action.fps);
    assert.ok(duration > 0 && duration <= 2000, `manifest ${id} clip duration`);
  }
  assert.equal(texts.size, 52, 'expected 36 distinct sentences and 16 distinct responses');
  return lines;
}

function checkProactive(actual, lines) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a proactive object');
  fields(actual, {
    variants: lines.filter(line => line.example).length, lines: lines.length,
    invitations: lines.filter(line => line.invite).length,
    default_off: true, preview_clean: true, focus_kept: true, manual_untouched: true,
    paused_reading: true, interrupted: true, cooldown_reopened: true, reply_once: true,
    signals_revoked: true, hidden_clean: true, disabled_idle_reads: 0,
    durations_ms: [6000, 15000], unanswered: [1, 1, 2, 0], intervals_ms: [3600000, 10800000, 3600000],
  }, 'proactive.');
  assert.ok(Number.isSafeInteger(actual.idle_reads) && actual.idle_reads > 0, 'proactive.idle_reads');
}

function near(actual, expected, tolerance, field) {
  assert.ok(Number.isFinite(actual) && Math.abs(actual - expected) <= tolerance, `${field}: ${actual} ≈ ${expected}`);
}

function series(values, targets, tolerance, field) {
  assert.ok(Array.isArray(values) && values.length === targets.length, field);
  targets.forEach((target, i) => near(values[i], target, tolerance, `${field}[${i}]`));
}

function checkLife(life, mac) {
  assert.ok(life && typeof life === 'object' && !Array.isArray(life), 'expected a life object');
  fields(life, {
    api: 1, bytes: 48, days: [1, 90, 91, 365, 366, 366], phases: [1, 1, 2, 2, 3, 3],
    reunion_count: 1, silent_next_ms: 0, hidden_reunion_count: 0,
    other_screen_visible: true, maximized_visible: true, current_fullscreen_hidden: true,
    resumed: true, long_name_fits: true,
  }, 'life.');
  near(life.reunion_dx, 0, 1e-6, 'life.reunion_dx');
  // The hosts drive these scenarios with injected clocks and local test events.
  if (mac) {
    fields(life, {
      unlock_reunions: {
        wakeFirst: true, unlockFirst: true, deadline: true, late: false, longLock: false, lockOnly: false,
        shortSleep: false, rollback: false, darkUnlock: false, hidden: false, hideAfterWake: false,
        fullscreen: false, fullscreenOnUnlock: false, noDisplay: false, paused: false, reduced: false,
        sleepAgain: false, writeFailure: false,
      },
      reunion_input: ['baseline', 'pending', 'crossing', 'playing', 'dwell', 'pressPending', 'pressPlaying'],
      display_sleep_reunions: [false, false, true],
    }, 'life.');
  } else {
    fields(life, {
      locked_reunion_count: 1, sweep_kept_reunion: true, hover_interrupted: true, foreground_resumed: true,
    }, 'life.');
  }
}

function checkGlide(r, mac) {
  // Unobstructed release at y=250, H=720, vx=±640 and vy=-640, right/left at each size.
  series(r.glide_tail_pt, [35.72233, 35.72233, 38.62977, 38.62977], 0.001, 'glide_tail_pt');
  series(r.glide_last_quarter, [0.13474, 0.13474, 0.13183, 0.13183], 0.0001, 'glide_last_quarter');
  near(mac ? r.glide_final_pt_per_second : r.glideSpeed, 176, 1, 'glide speed');
  // Five ground throws. The hosts sample the apex and touchdown at different intervals.
  const speeds = [640, 800, 1100, 1600, 2100];
  assert.deepEqual(mac ? r.throw_axis_pt_per_second : r.throws.map(t => t.speed), speeds);
  series(mac ? r.throw_reach_pt : r.throws.map(t => t.travel),
    [270.97453, 307.41523, 348.72773, 385.42599, 406.00479], 0.01, 'throw reach');
  series(mac ? r.throw_rise_pt : r.throws.map(t => t.rise), [81.92, 98, 119.02, 139.90, 152.27], 0.01, 'throw rise');
  series(mac ? r.throw_flight_ms : r.throws.map(t => t.duration), [886, 1007, 1162, 1314, 1402], 1, 'throw duration');
  const floor = mac ? 644 : 624;
  series(mac ? r.arc_apex : r.arcApex, [524.05356, floor - 81.92], 0.1, 'gesture apex');
  series(mac ? r.arc_landing : r.arcLanding, [670.97453, floor], 0.01, 'gesture landing');
}

const macPreviews = `
  actions adoption adoption-dark edge.climb edge.hang edge.peek-left edge.peek-right h.flutter h.pounce
  h.sneeze h.starplay help help-compact idle.front idle.loaf idle.look idle.rest idle.wash idle.yawn
  interaction interaction-dark interaction-reply interaction-with-pet life live-actions performances pet pet-pat
  play.roll rename run.edge swat touch.highfive touch.hover touch.swat transitions window-follow window-glide
  window-landing window-occluded window-run window-walk`.trim().split(/\s+/);
const winPreviews = `
  adoption pet pat chat life glide wall-catch rename help pet-150 look starplay rest peek-left peek-right climb
  hang front loaf hover run pounce swat highfive wash yawn roll flutter sneeze window-landing window-moved
  window-occluded transitions`.trim().split(/\s+/);

function readPreview(file, checkDimensions) {
  try {
    return decode(readFileSync(file), false, checkDimensions);
  } catch (error) {
    throw new Error(`${file}: ${error.message}`, { cause: error });
  }
}

function checkPreviews(directory, names) {
  for (const name of names) {
    const file = join(directory, name + '.png');
    const { data } = readPreview(file);
    // Screen-sized sheets may be opaque. Every preview needs more than a flat background.
    const first = data.readUInt32BE(0);
    let i = 0;
    while (i < data.length && (data[i + 3] < 8 || data.readUInt32BE(i) === first)) i += 4;
    assert.ok(i < data.length, file);
  }
}

// Compare at the same relative positions across DPI settings. Discard RGB
// outside the silhouette so transparent padding cannot make copies distinct.
function sampleBubble(file, { lines = false, proactive = false }) {
  const { data, width, height } = readPreview(file, proactive ? (w, h) => {
    assert.ok(w >= h && w <= 5 * h && w <= 2048 && h <= 1536, 'unexpected proactive bubble dimensions');
  } : undefined);
  const columns = 96, rows = 64;
  assert.ok(width >= columns && height >= rows, `${file}: too small for a full bubble`);
  if (proactive) {
    for (const x of [0, width - 1]) {
      for (const y of [0, height - 1]) {
        assert.equal(data[4 * (y * width + x) + 3], 0, `${file}: expected transparent corners`);
      }
    }
  }
  const pixels = Buffer.alloc(columns * rows * 4);
  let count = 0, sum = 0, squares = 0;
  for (let y = 0; y < rows; y++) {
    const row = Math.floor((y + 0.5) * height / rows) * width;
    for (let x = 0; x < columns; x++) {
      const src = 4 * (row + Math.floor((x + 0.5) * width / columns));
      if (data[src + 3] < 128) continue;
      const dst = 4 * (y * columns + x);
      pixels.writeUInt32BE(data.readUInt32BE(src), dst);
      const light = (data[src] + 2 * data[src + 1] + data[src + 2]) / 4;
      count++;
      sum += light;
      squares += light * light;
    }
  }
  const coverage = count / (columns * rows);
  assert.ok(coverage >= 0.25 && ((lines && !proactive) || coverage <= 0.995), `${file}: missing bubble silhouette`);
  // Look for contrast inside the artwork, independently of the transparent margin.
  assert.ok(squares / count - (sum / count) ** 2 >= 10 ** 2, `${file}: flat bubble interior`);
  return { pixels, width, height, data };
}

// Lines can share a theme, in which case only the text may differ. A recolor
// or a few changed pixels cannot stand in for a separate theme.
function distinct(file, pixels, other, previous, differentThemes = false) {
  const total = pixels.length / 4;
  const minOutline = differentThemes ? total * 0.005 : 0;
  const minChanges = total * (differentThemes ? 0.02 : 0.001);
  let outline = 0, changed = 0;
  for (let i = 0; i < pixels.length; i += 4) {
    if (!!pixels[i + 3] !== !!previous[i + 3]) {
      outline++;
      changed++;
    } else if (Math.max(Math.abs(pixels[i] - previous[i]), Math.abs(pixels[i + 1] - previous[i + 1]),
      Math.abs(pixels[i + 2] - previous[i + 2])) >= 24) changed++;
    if (outline >= minOutline && changed >= minChanges) return;
  }
  assert.fail(`${file} too similar to ${other}.png (outline ${outline}, visible changes ${changed} of ${total})`);
}

function checkBubbleImages(directory, names, { lines }) {
  const seen = new Map();
  let size;
  for (const name of names) {
    const file = join(directory, name + '.png');
    const { pixels, width, height } = sampleBubble(file, { lines });
    if (lines) {
      size ??= [width, height];
      assert.deepEqual([width, height], size, `${file}: inconsistent line dimensions`);
    }
    for (const [other, previous] of seen) distinct(file, pixels, other, previous, !lines);
    seen.set(name, pixels);
  }
  return seen;
}

function checkBubbles(directory, actual, expected) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a bubbles object');
  fields(actual, { ...expected, buttons_stable: true, long_text_fits: true }, 'bubbles.');
  const names = ['welcome', ...replyGroups.flatMap((group, i) =>
    expected.replies[i].map((_, j) => `${group}-${j + 1}`))];
  const themes = checkBubbleImages(join(directory, 'bubbles'), bubbleNames, { lines: false });
  const lines = checkBubbleImages(join(directory, 'bubbles', 'lines'), names, { lines: true });
  return new Map([...themes, ...lines]);
}

function pngNames(directory) {
  return new Set(readdirSync(directory, { withFileTypes: true })
    .filter(entry => entry.isFile() && /\.png$/i.test(entry.name)).map(entry => entry.name));
}

// Both native catalogues can include the measured controls in logical units.
// When supplied, check the bounds against the decoded bitmap, including ink
// inside each control. The outer outline alone is insufficient for a label.
function checkControls(file, { width, height, data }, layout, scale, asking) {
  assert.equal(layout?.width, width / scale, file + ' layout width');
  assert.equal(layout?.height, height / scale, file + ' layout height');
  for (const key of ['accept', 'later']) assert.equal(key in layout, asking, file + ' layout ' + key);
  const boxes = [];
  for (const key of asking ? ['close', 'accept', 'later'] : ['close']) {
    const rect = layout[key], label = file + ' layout ' + key;
    assert.ok(Array.isArray(rect) && rect.length === 4 && rect.every(Number.isFinite), label);
    const [x, y, w, h] = rect.map(n => n * scale);
    assert.ok(w > 0 && h > 0 && x >= 0 && y >= 0 && x + w <= width && y + h <= height, label);
    for (const box of boxes) {
      assert.ok(x + w <= box.x || x >= box.right || y + h <= box.y || y >= box.bottom, label + ' overlaps');
    }
    boxes.push({ x, y, right: x + w, bottom: y + h });
    let low = 255, high = 0;
    for (let row = Math.ceil(y + 0.2 * h); row < y + 0.8 * h; row++) {
      for (let col = Math.ceil(x + 0.2 * w); col < x + 0.8 * w; col++) {
        const offset = (row * width + col) * 4;
        if (data[offset + 3] < 128) assert.fail(label + ' outside silhouette');
        const light = (data[offset] + 2 * data[offset + 1] + data[offset + 2]) / 4;
        low = Math.min(low, light);
        high = Math.max(high, light);
      }
    }
    assert.ok(high - low >= 24, label + ' missing visible content');
  }
  if (asking) assert.ok(boxes[1].right <= boxes[2].x, file + ' expected accept left of later');
}

// Also usable for reviewing an isolated artwork export before the full replay.
// checkDefault additionally compares against every original conversation image.
export function checkProactiveImages(directory, mac, lines = starmoon().proactive, manual = []) {
  const folder = join(directory, 'lines');
  const files = pngNames(folder);
  const targets = new Map();
  for (const { id, bubble, invite } of lines) {
    const needsButtons = ['ears', 'note', 'burst'].includes(bubble);
    targets.set(id, { allowed: needsButtons && !invite ? null : bubble, asking: !!invite });
    if (invite) targets.set(id + '-yes', { allowed: 'accept', asking: false });
  }
  for (const name of targets.keys()) {
    assert.ok(files.delete(name + '.png'), `${join(folder, name)}.png: missing line image`);
  }
  assert.equal(files.size, 0, `${folder}: unexpected line images ${[...files].join(', ')}`);

  const positions = join(directory, mac ? 'geometry.json' : 'layout.json');
  const geometry = existsSync(positions) ? read(positions) : undefined;
  if (geometry !== undefined) {
    assert.ok(Number.isFinite(geometry?.scale) && geometry.scale > 0, positions + ' scale');
    assert.deepEqual(Object.keys(geometry.lines ?? {}).sort(), [...targets.keys()].sort(), positions + ' lines');
  }
  const readImage = (file, name) => {
    const image = sampleBubble(file, { proactive: true });
    if (name && geometry) {
      checkControls(file, image, geometry.lines[name], geometry.scale, targets.get(name).asking);
    }
    for (const [key, previous] of manual) distinct(file, image.pixels, 'bubbles/' + key, previous);
    return image.pixels;
  };
  const examples = new Map(), available = pngNames(directory);
  for (const name of [...bubbleNames, 'accept', 'preview']) {
    const file = join(directory, name + '.png');
    assert.ok(available.has(name + '.png'), `${file}: missing representative image`);
    const pixels = readImage(file);
    for (const [other, previous] of examples) distinct(file, pixels, other, previous, bubbleNames.includes(name));
    examples.set(name, pixels);
  }

  // A representative may also be its own full-size line. A preview, a
  // different theme, or a response in place of the prompt may never be.
  const seen = new Map();
  for (const [name, { allowed }] of targets) {
    const file = join(folder, name + '.png');
    const pixels = readImage(file, name);
    for (const [other, previous] of seen) distinct(file, pixels, other, previous);
    for (const [other, previous] of examples) {
      if (other !== allowed) distinct(file, pixels, other, previous);
    }
    seen.set(name, pixels);
  }
}

export function checkDefault(file, mac) {
  const s = starmoon();
  const directory = dirname(file);
  const r = readReport(file);
  fields(r, {
    physical_tiles: s.used.length, transition_tiles: s.transitions.length, transition_seen: s.transitions,
    pointer_delay_ms: 0, hover_gate_ms: 200,
  });
  checkLife(r.life, mac);
  checkProactive(r.proactive, s.proactive);
  const manual = checkBubbles(directory, r.bubbles, s.bubbles);
  checkGlide(r, mac);
  if (mac) {
    fields(r, {
      result: 'passed', profile_reopens: 3, visible_windows_at_exit: 0, sizes_pt: [96, 104], render_scales: [1, 2],
      actions: s.codes, atlas_frames: s.actionFrames.length, live_tiles: s.live, performance_tiles: s.shows,
      performance_reduced_tiles: s.manual.map(reduced), performance_drag_interruptions: s.manual.length,
      autonomous_performances: s.automatic, unique_replies_per_button: s.replies,
      hover_invite_ms: 1200, highfive_withdraw_ms: 3717, passive_elapsed_ms: 360000, window_source: 'synthetic',
      wall_contact_ms: [253, 253, 242, 242], glide_wall_contact_ms: [780, 780, 719, 719], glide_ledge_catches: 4,
    });
    series(r.glide_reach_pt, [508.83118, 508.83118, 517.13325, 517.13325], 0.01, 'glide_reach_pt');
    for (const key of ['assertions', 'touch_clicks', 'touch_pixel_samples', 'first_floor_activity_ms',
      'transition_presses', 'windowserver_body_hits', 'windowserver_clear_passes']) {
      assert.ok(Number.isInteger(r[key]) && r[key] > 0, key);
    }
    // The separate --self-test-windows route is not part of the standard CI invocation.
    const windows = join(directory, 'windowserver.json');
    if (existsSync(windows)) fields(readReport(windows), {
      result: 'passed', visible_windows_at_exit: 0, window_source: 'WindowServer-owned',
      paused_floor_wakeups_400ms: 0, reduced_floor_wakeups_400ms: 0, support_reads_600ms: 2,
    });
  } else {
    fields(r, {
      passed: true, abi: 1, hidden: true, reopens: 3, actions: s.codes.length,
      tiles: s.actionFrames.length, swatTiles: s.swats.length, performanceTiles: s.shows.length,
      replies: s.replies.reduce((a, b) => a + b), panels: 5, clockTestMs: 360000, pngs: winPreviews.length,
      zoneTouches: 24, transitionTouches: 4, windowLosses: 3, floorSamples: 0, spreadMs: 320, tossMs: 886,
    });
    assert.ok(Number.isInteger(r.autonomousShows) && r.autonomousShows >= 15, 'autonomousShows');
    assert.ok(Number.isInteger(r.firstFloorActivityMs) && r.firstFloorActivityMs > 0, 'firstFloorActivityMs');
    assert.ok(Number.isInteger(r.flightSamples) && Number.isInteger(r.flightTicks) &&
      r.flightSamples > 0 && r.flightSamples * 3 < r.flightTicks, 'flightSamples');
  }
  checkPreviews(directory, mac ? macPreviews : winPreviews);
  if (!mac) assert.equal(pngNames(directory).size, r.pngs, 'Windows root PNG count');
  checkProactiveImages(join(directory, 'proactive'), mac, s.proactive, manual);
  // Check the native SQLite migration last so a compatible host that lacks
  // it still exercises all other gates on its original, unmodified report.
  if (!mac) assert.equal(r.upgraded, true, 'upgraded');
}

const samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];

// These fixtures use short non-looping clips, with no joins. At the end of a
// performance the first idle frame is visible. An ordinary pat lasts 700 ms.
function replay(action, { event, physical }, still) {
  const sit = event('pose.sit');
  const stops = [];
  for (const i of action.frames.keys()) {
    stops.push(action.ms ? (stops.at(-1) ?? 0) + action.ms[i] : Math.ceil((i + 1) * 1000 / action.fps));
  }
  const duration = action === event('touch.pat') ? 700 : stops.at(-1);
  const tiles = [], clips = [], next = [];
  for (const t of samples) {
    const done = t >= duration;
    const index = stops.findIndex(stop => t < stop);
    const tile = done ? sit.frames[0] : still ? reduced(action) : action.frames.at(index);
    tiles.push(physical(tile));
    clips.push(done ? sit.id : action.id);
    if (done) next.push(still ? 0 : Math.ceil(1000 / sit.fps));
    else next.push(still ? Math.min(250, duration - t) : (stops[index] ?? duration) - t);
  }
  return { tiles, clips, next };
}

function checkGridImage(file, color) {
  const { data, width, height } = decode(readFileSync(file), false);
  assert.deepEqual([width, height], [96, 96], file);
  // Scale the fixture's [24,104) × [16,112) rectangle from 128 to 96 pt.
  // Allow the native interpolation fringe, but verify the entire silhouette and fill.
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = (y * width + x) * 4;
      const inside = x >= 18 && x < 78 && y >= 12 && y < 84;
      assert.equal(data[i + 3] >= 128, inside, file);
      if (x < 16 || x >= 80 || y < 10 || y >= 86) assert.equal(data[i + 3], 0, file);
      if (x >= 20 && x < 76 && y >= 14 && y < 82) {
        assert.equal(data[i + 3], 255, file);
        for (let c = 0; c < 3; c++) assert.ok(Math.abs(data[i + c] - color[c]) <= 2, file);
      }
    }
  }
}

export function checkGrid(stage, mac, directory = join('dist/pack-test', stage)) {
  const grid = pack(`assets/tests/fixtures/grid-${stage}.json`);
  const { m, event, manual, physical } = grid;
  assert.ok(!('proactive' in m), 'test.grid must remain a legacy pack without proactive lines');
  const expanded = stage === 'b';
  fields(m, {
    id: 'test.grid', defaultName: '校验', displayName: '校验', version: expanded ? '1.1.0' : '1.0.0',
    cell: 128, columns: 3, rows: expanded ? 3 : 2, baseline: 112, welcome: '测试',
  });
  assert.deepEqual(m.replies.greet.map(item => item.text), [expanded ? '{name}扩展' : '{name}基础']);
  const labels = m.manual.map(item => item.label);
  assert.deepEqual(labels, expanded ? ['闪烁', '变色'] : ['闪烁']);
  const ids = manual.map(a => a.id);
  assert.deepEqual(ids, expanded ? ['blink', 'flash'] : ['blink']);
  const sit = event('pose.sit');
  const hold = m.events['drag.hold'] ? event('drag.hold') : sit;
  assert.deepEqual([sit.id, hold.id], ['sit', expanded ? 'hold' : 'sit']);
  const touch = (x, y) => {
    const zone = m.zones[sit.zones].find(({ rect: [l, t, r, b] }) => x >= l && x < r && y >= t && y < b);
    return event(zone?.event ?? 'touch.pat');
  };
  const menu = manual.at(-1), face = touch(0.43, 0.42), zone = touch(0.32, 0.72);
  assert.equal(face, menu);
  assert.equal(zone.id, expanded ? 'flash' : 'tap');
  assert.equal(physical(hold.frames[0]), expanded ? 7 : 0);
  const r = readReport(join(directory, 'report.json'));
  fields(r, {
    passed: true, id: m.id, default_name: m.defaultName, cell: m.cell, columns: m.columns, rows: m.rows,
    baseline: m.baseline, menu: labels, samples_ms: samples, menu_clip: menu.id, face_clip: face.id,
    zone_clip: zone.id, end_clip: sit.id, alpha_hit: true, corner_passthrough: true,
    hold_tile: physical(hold.frames[0]), welcome_bubble: 1, greet_bubble: 1,
  });
  if (mac) fields(r, { version: m.version, menu_first_clips: ids, reduced_clip: menu.id });
  for (const key of mac ? ['ledge_error_pt', 'ledge_error_104_pt'] : ['ledge_error_pt']) {
    assert.ok(Number.isFinite(r[key]) && r[key] >= 0 && r[key] <= 1e-6, key);
  }
  const probes = { menu, face, zone, reduced: menu };
  // Newer Mac runs also replay both facings and the opposite side of the custom zone.
  if (mac && ('turned_zone_clip' in r || 'greet_reply' in r)) {
    const [greet] = m.replies.greet;
    fields(r, {
      greet_reply: greet.text.replace('{name}', m.defaultName), greet_clip: grid.resolve(greet).id,
      can_walk: false, can_run: false, autonomous_moved: false,
      turned_zone_flipped: !r.zone_flipped, opposite_clip: 'tap', turned_zone_clip: zone.id,
    });
    assert.equal(typeof r.zone_flipped, 'boolean');
    assert.ok(Array.isArray(r.autonomous_starts) && r.autonomous_starts.length === 2);
    assert.deepEqual(new Set(r.autonomous_starts), new Set(grid.autonomy.map(a => a.id)));
    probes.turned_zone = zone;
    probes.opposite = touch(0.68, 0.72);
  }
  for (const [key, action] of Object.entries(probes)) {
    const { tiles, clips, next } = replay(action, grid, key === 'reduced');
    fields(r, { [key + '_tiles']: tiles });
    if (mac) fields(r, { [key + '_clips']: clips, [key + '_next_ms']: next });
  }
  assert.equal(r.menu_tiles[0], expanded ? 6 : 4);
  for (const name of ['menu', 'face']) {
    checkGridImage(join(directory, name + '.png'), expanded ? [99, 143, 238] : [255, 119, 81]);
  }
}

// Node 22.12 predates import.meta.main.
if (import.meta.main ?? (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url)) {
  assert.ok(['darwin', 'win32'].includes(process.platform), 'expected a native desktop host');
  const mac = process.platform === 'darwin';
  const files = mac ? ['dist/mac-selftest/results.json'] : globSync('dist/windows-test/*/report.json');
  assert.equal(files.length, 1, 'expected a single native report');
  checkDefault(files[0], mac);
  checkGrid('a', mac);
  checkGrid('b', mac);
}
