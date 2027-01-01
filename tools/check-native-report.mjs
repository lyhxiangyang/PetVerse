import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { existsSync, globSync, lstatSync, readdirSync, readFileSync } from 'node:fs';
import { basename, dirname, join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { decode } from '../assets/tools/png.mjs';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { checkBuiltinEvents } from './builtin-events.mjs';
import { bindings, checkPreview, duration, fields, hitPart, read, samples, speech, starId, qingyaId } from './native-pack.mjs';
import { checkLedge, checkLedgeImages, checkRoam, checkRoamImages } from './roam-report.mjs';
import { checkChain, checkChainImages } from './chain-report.mjs';
import { checkBubble, checkBubbleImages } from './bubble-report.mjs';
import { checkCompanion, checkCompanionImages } from './companion-report.mjs';
import { checkManagement, checkManagementImages } from './management-report.mjs';
import { checkDesktopReplay } from './desktop-report.mjs';
import { checkJournalImages } from './journal-report.mjs';
export { checkJournalImages };
export { checkDesktop } from './desktop-report.mjs';
export { checkManagement, checkManagementImages };
export { checkCompanion, checkCompanionImages };
export { checkBubble, checkBubbleImages, checkChain, checkChainImages, checkLedge, checkLedgeImages, checkRoam, checkRoamImages };

const range = (start, end) => Array.from({ length: end - start }, (_, i) => i + start);
const unique = values => [...new Set(values)].sort((a, b) => a - b);
const reduced = action => action.reduced ?? action.frames[0];
const frames = actions => unique(actions.flatMap(a => [...a.frames, reduced(a)]));
// PV_BUBBLE_* values start at 1. Evidence file names follow the framework styles.
const bubbleNames = ['cloud', 'ears', 'night', 'note', 'burst', 'mist'];
const replyGroups = ['greet', 'affection', 'joke'];

const representatives = ['B03', 'B07', 'B13', 'B19', 'B26', 'B33'];
const styleExamples = ['B03', 'B10', 'B01', 'B24', 'B06', 'B33'];

function readReport(file) {
  const report = read(file);
  const retired = /^upgraded$|chase|tease|wave|stalk|^miss|play_?round|repeat_?play|pointer|cursor|mouse_?(reads|samples)/i;
  for (const key of Object.keys(report)) {
    if (key !== 'pointer_delay_ms') assert.doesNotMatch(key, retired, `${file}: retired evidence ${key}`);
  }
  return report;
}

// Only the fixture checks below depend on a particular set of actions or menu items.
function pack(file) {
  const m = read(file);
  const { event, manual, autonomy } = bindings(m);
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
  return { m, event, manual, autonomy, physical, used, actionFrames, transitions };
}

function starmoon() {
  const { m, event, manual, autonomy, used, actionFrames, transitions } = pack('assets/starmoon/manifest.json');
  checkBuiltinEvents(m);
  fields(m, {
    packId: starId, displayName: '星月龙猫', defaultName: '星月',
    cell: 256, baseline: 250, facing: 'right', hit: 'alpha',
  });
  assert.deepEqual(['reunion.calm', 'reunion.play'].map(key => event(key).id), ['reunion.calm', 'reunion.play']);
  assert.deepEqual(replyGroups.map(group => event('chat.' + group).id), ['touch.pat', 'touch.pat', 'touch.swat']);
  assert.deepEqual(m.reactions[m.events['touch.pat'].reaction], { clip: 'touch.pat', fx: 'heart' });
  assert.deepEqual(m.reactions[m.events['touch.part.face'].reaction], { clip: 'h.sneeze', fx: 'spark' });
  assert.deepEqual(autonomy.map(a => a.id), ['idle.look', 'h.starplay', 'idle.rest', 'h.pounce',
    'idle.wash', 'idle.yawn', 'play.roll', 'h.flutter', 'h.sneeze']);
  const code = action => m.actions.indexOf(action) + 1;
  const codes = m.actions.map(code);
  // Original 26 clips. Landing uses 46 only in reduced mode, and
  // both phases of the invitation share the reduced pose at 140.
  const starts = [0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95, 103,
    111, 119, 127, 135, 141, 147, 159, 171, 183, 195, 207];
  for (let i = 0; i < starts.length - 1; i++) {
    const expected = range(starts[i], starts[i + 1]);
    if (i === 20) expected.unshift(140);
    assert.deepEqual(frames([m.actions[i]]), expected, 'action ' + (i + 1));
  }
  assert.deepEqual([event('invite.offer'), event('invite.hit')], m.actions.slice(19, 21));
  assert.deepEqual([event('invite.offer').id, event('invite.hit').id], ['touch.highfive', 'touch.answer']);
  assert.deepEqual(event('invite.offer').acceptWindowMs, [417, 3300]);
  // Added reactions reuse the original art, so counting tiles cannot cover them.
  const extra = [
    ['drag.catch', 'catch.tuck', [32, 30, 28], [50, 60, 50], 28],
    ['drag.wait', 'held.flap', [186, 187, 188], [55, 65, 60], 187],
    ['throw.up', 'launch', [34, 36], [32, 32], 34],
    ['land.hard', 'land.deep', [43, 44, 45], [89, 40, 54], 46],
    ['land.soft', 'land.light', [44, 45], [75, 108], 46],
    ['ledge.lost', 'slip', [190, 192], [40, 40], 190],
  ];
  assert.equal(codes.length, 26 + extra.length + 11 + 27 + 10 + 4 + 2);
  for (const [i, [key, id, frames, ms, reduced]] of extra.entries()) {
    assert.equal(code(event(key)), 27 + i, key);
    fields(event(key), { id, frames, ms, reduced, loop: false }, key + '.');
  }
  // Ready reuses 211–214 and place reuses 213–214. The complete
  // transition path must still be observed independently.
  assert.deepEqual(actionFrames, [...range(0, 207), ...range(211, 262)]);
  assert.deepEqual(m.transitions.path, [210, 209, 208, 207, 211, 212, 213, 214]);
  assert.deepEqual(used, range(0, 256));
  const expected = range(0, used.length);
  expected.splice(46, 0, 0);
  for (const index of [146, 158, 170, 182, 194]) expected.splice(index, 0, 94);
  assert.deepEqual(m.cellMap, expected);

  const framework = speech();
  assert.deepEqual([framework.inviteLabel, ...m.manual.map(item => item.name)],
    ['击掌', '洗脸', '伸懒腰', '打滚', '扇翅膀', '星星喷嚏']);
  assert.deepEqual(manual.map(code), [20, 22, 23, 24, 25, 26]);
  const shows = frames([...manual, event('invite.hit')]);
  const automatic = autonomy.filter(a => manual.includes(a)).map(code);
  assert.deepEqual(automatic, range(22, 27));
  const live = ['touch.part.paw', 'pose.base', 'pose.rest', 'hover.greet', 'travel.run'].map(event);
  const pounce = event('idle.hop');
  assert.equal(code(pounce), 19);
  assert.deepEqual(live.map(code), [2, 15, 16, 17, 18]);
  const groups = replyGroups.map(group => framework.replies[group]);
  const replies = groups.map(group => group.length);
  assert.deepEqual(replies, [4, 4, 4]);
  const texts = [framework.welcome];
  for (const line of groups.flat()) {
    assert.deepEqual(Object.keys(line).sort(), ['bubble', 'text']);
    texts.push(line.text);
  }
  assert.ok(texts.every(validText) && new Set(texts).size === 13, 'framework welcome and replies');
  const bubbles = {
    welcome: bubbleNames.indexOf(framework.welcomeBubble) + 1,
    replies: groups.map(group => group.map(line => bubbleNames.indexOf(line.bubble) + 1)),
  };
  assert.deepEqual(bubbles, { welcome: 1, replies: [[1, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]] }, 'framework bubbles');
  return { codes, actionFrames, transitions, used, shows, manual, automatic, replies, bubbles,
    proactive: proactiveLines(framework, event), live: frames([...live, pounce]), swats: frames([live[0]]) };
}

function validText(value) {
  return typeof value === 'string' && value.trim().length > 0 && !/[{}]/.test(value);
}

// Framework speech carries event semantics only. Check the actual performance
// separately against the full release pack, never against the host's totals.
export function proactiveLines(framework, event, packId = starId) {
  assert.ok(packId === starId || packId === qingyaId, 'expected a built-in pack');
  const library = framework.proactive;
  assert.ok(Array.isArray(library?.lines) && library.lines.length === 36, 'framework proactive.lines');
  assert.deepEqual(Object.keys(library), ['lines'], 'framework proactive fields');
  const byId = new Map(library.lines.map(line => [line?.id, line]));
  const lines = [];
  const topics = ['daily', 'affection', 'night', 'secret', 'surprise', 'quiet'];
  const answers = {
    B07: 'cozy', B08: 'tidy', B09: 'breeze', B11: 'cozy',
    B19: 'spark', B20: 'look', B21: 'tap', B22: 'gaze', B23: 'rest',
    B25: 'surprise', B26: 'spark', B27: 'breeze', B28: 'hop', B29: 'roll',
    B30: 'tidy', B35: 'stretch',
  };
  const clips = packId === starId ? {
    cozy: 'touch.pat', tidy: 'idle.wash', breeze: 'h.flutter', spark: 'h.starplay', look: 'idle.look',
    tap: 'touch.swat', gaze: 'touch.hover', rest: 'idle.rest', surprise: 'h.sneeze', hop: 'h.pounce',
    roll: 'play.roll', stretch: 'idle.yawn',
  } : {
    cozy: 'answer.cozy', tidy: 'idle.tidy', breeze: 'answer.breeze', spark: 'answer.spark', look: 'answer.look',
    tap: 'answer.tap', gaze: 'answer.gaze', rest: 'answer.rest', surprise: 'idle.surprise', hop: 'answer.hop',
    roll: 'idle.roll', stretch: 'stretch',
  };
  const texts = new Set();
  for (const n of range(1, 37)) {
    const id = 'B' + String(n).padStart(2, '0');
    const line = byId.get(id);
    assert.ok(line, 'framework missing ' + id);
    lines.push(line);
    const group = Math.floor((n - 1) / 6), topic = n >= 35 ? 'break' : topics[group];
    const bubble = ({ B01: 'night', B06: 'burst' })[id] ?? bubbleNames[group];
    const when = ['night', 'break'].includes(topic) ? topic :
      ({ B01: 'evening', B02: 'morning', B34: 'evening' })[id] ?? 'settled';
    const minDay = ({ B25: 91, B27: 366, B29: 91, B30: 366 })[id] ?? 1;
    const example = styleExamples.includes(id);
    const keys = ['id', 'topic', 'bubble', 'when', 'minDay', 'text', 'pose', 'mind', 'example', 'invite'];
    assert.ok(Object.keys(line).every(key => keys.includes(key)), id + ' unexpected speech field');
    fields(line, { bubble, topic, when, minDay, example: example ? true : undefined }, id + '.');
    if (example) {
      fields(line, { bubble: bubbleNames[styleExamples.indexOf(id)], pose: undefined, mind: undefined }, id + '.');
    }
    assert.ok(validText(line.text), id + '.text');
    texts.add(line.text);
    assert.equal('invite' in line, id in answers, id + '.invite');
    if (!(id in answers)) continue;
    const invite = line.invite, answer = answers[id];
    assert.deepEqual(Object.keys(invite ?? {}).sort(), ['accept', 'event', 'later', 'reply'], id + '.invite');
    assert.equal(invite.event, 'answer.' + answer, id + '.invite.event');
    for (const key of ['accept', 'later', 'reply']) assert.ok(validText(invite[key]), id + '.invite.' + key);
    assert.notEqual(invite.accept, invite.later, id + ' buttons');
    texts.add(invite.reply);
    const action = event(invite.event);
    assert.equal(action.id, clips[answer], id + ' answer binding');
    assert.equal(packId === qingyaId && action.loop === undefined ? false : action.loop,
      false, id + ' non-looping clip');
    assert.ok(duration(action) <= 2000, id + ' clip duration');
  }
  assert.equal(texts.size, 52, 'expected 36 distinct sentences and 16 distinct responses');
  // The two packs share all original lines, buttons and replies verbatim.
  const copy = lines.map(({ id, text, invite }) => [id, text, invite?.accept, invite?.later, invite?.reply]);
  assert.equal(createHash('sha256').update(JSON.stringify(copy)).digest('hex'),
    'eb4581f41228fe23a63ccb1ae00a06b6d9315aa48ea338fc20c0351283ff8b77', 'framework speech changed');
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
    assert.ok(['reunion.calm', 'reunion.play'].includes(life.reunion_clip), 'life.reunion_clip');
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
  actions actions-qingya adoption adoption-dark edge.climb edge.hang edge.peek-left edge.peek-right h.flutter h.pounce
  h.sneeze h.starplay help help-compact idle.front idle.loaf idle.look idle.rest idle.wash idle.yawn
  interaction interaction-dark interaction-reply interaction-with-pet life live-actions performances pet pet-pat
  play.roll rename run.edge swat touch.highfive touch.hover touch.swat transitions window-follow window-glide
  window-landing window-occluded window-run window-walk`.trim().split(/\s+/);
const winPreviews = `
  adoption pet pat chat life glide wall-catch rename help pet-150 look starplay rest peek-left peek-right climb
  hang front loaf hover run pounce swat highfive wash yawn roll flutter sneeze window-landing window-moved
  window-occluded transitions`.trim().split(/\s+/);

function readPreview(file, checkDimensions, bytes) {
  try {
    return decode(bytes ?? readFileSync(file), false, checkDimensions);
  } catch (error) {
    throw new Error(`${file}: ${error.message}`, { cause: error });
  }
}

function checkPreviews(directory, names, compare = false) {
  const seen = new Map();
  for (const name of names) {
    const file = join(directory, name + '.png');
    const overview = name === 'actions' || name === 'actions-qingya';
    const { data, width, height } = readPreview(file, overview ? (w, h) => {
      assert.ok(w <= 4096 && h <= 4096, 'action sheet exceeds 4096px');
    } : undefined);
    // Screen-sized sheets may be opaque. Every preview needs more than a flat background.
    const first = data.readUInt32BE(0);
    let i = 0;
    while (i < data.length && (data[i + 3] < 8 || data.readUInt32BE(i) === first)) i += 4;
    assert.ok(i < data.length, file);
    if (compare) {
      const { pixels, count } = samplePixels(data, width, height);
      assert.ok(count > 0, file + ' missing visible content');
      for (const [other, previous] of seen) distinct(file, pixels, other, previous);
      seen.set(name, pixels);
    }
  }
}

function checkCompanions(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a companions object');
  const required = {
    schema: 7, store_version: 5, distinct_instances: true, same_pack: true, reopened_active: true,
    state_isolated: true, stale_input_rejected: true, preview_isolated: true, menu_switch: true,
    framework_speech: true,
  };
  fields(actual, required, 'companions.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected companions data');
}

// SINGLE is the normal app route. LOCAL's independent menu_switch test is still required.
function checkAdoption(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected an adoption object');
  const { m: qingya, used, event } = pack('assets/qingya/manifest.json');
  checkBuiltinEvents(qingya);
  fields(qingya, {
    packId: qingyaId, displayName: '晴芽', defaultName: '晴芽', cellMap: undefined,
    cell: 256, baseline: 250, facing: 'right', hit: 'alpha',
  }, 'qingya.');
  assert.deepEqual(used, range(0, 220), 'qingya used tiles');
  proactiveLines(speech(), event, qingya.packId);
  const required = {
    mode: 3, packs: [starId, qingya.packId],
    initial_empty: true, cancel_clean: true, can_repick: true, keyboard: true,
    default_names: true, custom_names: true, reopened: true, preferences: true, single_only: true,
    wrong_pack_rejected: true, preview_isolated: true, silent_start: true,
  };
  fields(actual, required, 'adoption.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected adoption data');
}

export function checkPlay(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a play object');
  const required = {
    api: 1, events: 98, sizes: [96, 104], packs: ['starmoon', 'qingya'],
    ride: true, brake: true, catch: true, place: true, swing: true, release: true,
    echo: true, keyboard: true, cancel: true, reduced: true, stale: true,
  };
  fields(actual, required, 'play.');
  assert.equal(Object.keys(actual).length, Object.keys(required).length, 'unexpected play data');
}

// Compare at the same relative positions across DPI settings. Discard RGB
// outside the silhouette so transparent padding cannot make copies distinct.
const columns = 96, rows = 64;
function samplePixels(data, width, height) {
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
  return { pixels, count, squares, sum };
}

function sampleBubble(file, { lines = false, proactive = false, bytes }) {
  const { data, width, height } = readPreview(file, proactive ? (w, h) => {
    assert.ok(w >= h && w <= 5 * h && w <= 2048 && h <= 1536, 'unexpected proactive bubble dimensions');
  } : undefined, bytes);
  assert.ok(width >= columns && height >= rows, `${file}: too small for a full bubble`);
  if (proactive) {
    for (const x of [0, width - 1]) {
      for (const y of [0, height - 1]) {
        assert.equal(data[4 * (y * width + x) + 3], 0, `${file}: expected transparent corners`);
      }
    }
  }
  const { pixels, count, squares, sum } = samplePixels(data, width, height);
  const coverage = count / (columns * rows);
  assert.ok(coverage >= 0.25 && ((lines && !proactive) || coverage <= 0.995), `${file}: missing bubble silhouette`);
  // Look for contrast inside the artwork, independently of the transparent margin.
  assert.ok(squares / count - (sum / count) ** 2 >= 10 ** 2, `${file}: flat bubble interior`);
  return { pixels, width, height, data };
}

// Lines can share a theme, in which case only the text may differ. A recolor
// or a few changed pixels cannot stand in for a separate theme.
function distinct(file, pixels, other, previous, differentThemes = false, minFraction = 0.001) {
  const total = pixels.length / 4;
  const minOutline = differentThemes ? total * 0.005 : 0;
  const minChanges = total * (differentThemes ? 0.02 : minFraction);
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

function checkSpeechImages(directory, names, { lines }) {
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
  const themes = checkSpeechImages(join(directory, 'bubbles'), bubbleNames, { lines: false });
  const lines = checkSpeechImages(join(directory, 'bubbles', 'lines'), names, { lines: true });
  return new Map([...themes, ...lines]);
}

function pngNames(directory) {
  return new Set(readdirSync(directory, { withFileTypes: true })
    .filter(entry => entry.isFile() && /\.png$/i.test(entry.name)).map(entry => entry.name));
}

// Compare the decoded views at matching relative positions, independent of the host DPI.
export function checkAdoptionImages(directory) {
  assert.ok(lstatSync(directory).isDirectory(), 'expected an adoption directory without a link');
  const files = readdirSync(directory).filter(name => /\.png$/i.test(name));
  const seen = new Map();
  let regular;
  for (const name of ['welcome', 'starmoon', 'qingya', 'compact']) {
    const file = join(directory, name + '.png');
    assert.ok(files.includes(name + '.png') && lstatSync(file).isFile(), `${file}: missing regular adoption image`);
    const { data, width, height } = readPreview(file, (w, h) => {
      assert.ok(w >= 240 && h >= 300 && w <= 2 * h && h <= 2 * w, 'unexpected adoption dimensions');
    });
    regular ??= [width, height];
    if (name === 'compact') {
      assert.ok(width < regular[0] && width / height < regular[0] / regular[1], `${file}: expected a narrower layout`);
    } else {
      assert.deepEqual([width, height], regular, `${file}: inconsistent adoption dimensions`);
    }
    const { pixels, count, squares, sum } = samplePixels(data, width, height);
    assert.ok(count >= columns * rows * 0.75, `${file}: missing visible window`);
    assert.ok(squares / count - (sum / count) ** 2 >= 10 ** 2, `${file}: flat window interior`);
    // A card and the confirmation button change together. Ignore tiny edits to a copy.
    for (const [other, previous] of seen) distinct(file, pixels, other, previous, false, 0.01);
    seen.set(name, pixels);
  }
  assert.equal(files.length, seen.size, 'unexpected adoption images');
}

export function checkPlayImages(directory) {
  assert.ok(lstatSync(directory).isDirectory(), 'expected a play directory without a link');
  const files = new Set(readdirSync(directory));
  const seen = new Map();
  for (const name of ['star-input', 'star-replay', 'qingya-input', 'qingya-replay']) {
    const file = join(directory, name + '.png');
    const stat = files.delete(name + '.png') && lstatSync(file);
    assert.ok(stat && stat.isFile(), file + ': missing regular play image');
    assert.ok(stat.size <= 8 * 1024 * 1024, file + ': oversized play image');
    const { data, width, height } = readPreview(file, (w, h) => {
      assert.ok(w >= 210 && w <= 1280 && h >= 104 && h <= 1024, 'unexpected play dimensions');
    });
    const { pixels, count, squares, sum } = samplePixels(data, width, height);
    assert.ok(count >= columns * rows * 0.5, file + ': missing visible panel');
    assert.ok(squares / count - (sum / count) ** 2 >= 10 ** 2, file + ': flat panel interior');
    // Compare across characters as well as across phases. Ignore metadata,
    // invisible RGB and tiny edits to a copy of the same control.
    for (const [other, previous] of seen) distinct(file, pixels, other, previous, false, 0.01);
    seen.set(name, pixels);
  }
  if (files.delete('extra')) assert.ok(lstatSync(join(directory, 'extra')).isDirectory(), 'invalid play extra');
  assert.equal(files.size, 0, 'unexpected play files');
}

// Both native catalogues record the measured controls in logical units.
// Check the bounds and the ink inside each control against the decoded bitmap.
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
    const representative = representatives[bubbleNames.indexOf(bubble)] === id;
    targets.set(id, { allowed: representative ? bubble : null, asking: !!invite });
    if (invite) targets.set(id + '-yes', { allowed: 'accept', asking: false });
  }
  for (const name of targets.keys()) {
    assert.ok(files.delete(name + '.png'), `${join(folder, name)}.png: missing line image`);
  }
  assert.equal(files.size, 0, `${folder}: unexpected line images ${[...files].join(', ')}`);

  const positions = join(directory, mac ? 'geometry.json' : 'layout.json');
  const geometry = read(positions);
  assert.ok(Number.isFinite(geometry?.scale) && geometry.scale > 0, positions + ' scale');
  assert.deepEqual(Object.keys(geometry.lines ?? {}).sort(), [...targets.keys()].sort(), positions + ' lines');
  const readImage = (file, name) => {
    const image = sampleBubble(file, { proactive: true });
    if (name) {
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

  // The by-ID representatives and the manual style demos have different
  // sources. The former are drawn with the same layout as the full-size lines.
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
  for (const [index, id] of representatives.entries()) {
    const style = bubbleNames[index];
    assert.ok(examples.get(style).equals(seen.get(id)), style + '.png must show ' + id);
  }
}

// The two packs can share dialogue. Compare the actual ask/reply pair for
// each, not one pack against the other. Layout uses the proactive controls.
export function checkDesktopImages(directory) {
  assert.ok(lstatSync(dirname(directory)).isDirectory() && lstatSync(directory).isDirectory(),
    'expected a desktop directory without a link');
  const files = new Set(readdirSync(directory));
  const names = ['star-ask', 'star-reply', 'qingya-ask', 'qingya-reply'];
  function bytes(name, limit) {
    assert.ok(files.delete(name), name + ': missing desktop evidence');
    const file = join(directory, name);
    try {
      assert.equal(lstatSync(file).nlink, 1, 'unexpected link');
      return readRegular(file, limit);
    } catch (error) {
      throw new Error(name + ': ' + (error.syscall ? error.code : error.message));
    }
  }
  function exactKeys(value, keys, label) {
    assert.ok(value && typeof value === 'object' && !Array.isArray(value) &&
      Object.keys(value).length === keys.length && keys.every(k => Object.hasOwn(value, k)), label);
  }
  const raw = bytes('layout.json', 1 / 16);
  let layout;
  try {
    layout = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(raw));
  } catch {
    assert.fail('invalid desktop layout.json');
  }
  exactKeys(layout, ['scale', 'lines'], 'desktop layout fields');
  const { scale, lines } = layout;
  assert.ok(Number.isFinite(scale) && scale >= 1 && scale <= 4, 'desktop layout scale');
  exactKeys(lines, names, 'desktop layout lines');
  let question;
  for (const name of names) {
    const asking = name.endsWith('-ask');
    const keys = ['width', 'height', 'close'];
    if (asking) keys.push('accept', 'later');
    exactKeys(lines[name], keys, name + ' desktop controls');
    assert.ok(Number.isFinite(lines[name].width) && Number.isFinite(lines[name].height), name + ' layout size');
    const file = name + '.png';
    const image = sampleBubble(file, { proactive: true, bytes: bytes(file, 8) });
    checkControls(file, image, lines[name], scale, asking);
    if (asking) question = image.pixels;
    else distinct(file, image.pixels, name.replace('-reply', '-ask'), question, false, 0.01);
  }
  assert.equal(files.size, 0, 'unexpected desktop files');
}

export function checkDefault(file, mac) {
  const s = starmoon();
  const directory = dirname(file);
  assert.ok(lstatSync(directory).isDirectory() && lstatSync(file).isFile(), 'expected a regular native report');
  if (!mac) {
    // Windows retains report.json for existing consumers alongside results.json.
    const peer = join(directory, basename(file) === 'report.json' ? 'results.json' : 'report.json');
    assert.ok(lstatSync(peer).isFile() && readFileSync(file).equals(readFileSync(peer)),
      'Windows report.json and results.json must match');
  }
  const r = readReport(file);
  fields(r, {
    physical_tiles: s.used.length, transition_tiles: s.transitions.length, transition_seen: s.transitions,
    pointer_delay_ms: 0, hover_gate_ms: 200,
  });
  checkCompanions(r.companions);
  checkAdoption(r.adoption);
  checkPlay(r.play);
  checkRoam(r.roam);
  checkLedge(r.ledge);
  checkChain(r.chain);
  checkBubble(r.bubble);
  checkCompanion(r.companion);
  checkManagement(r.management);
  const runtime = checkDesktopReplay(r.desktop, mac);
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
      passed: true, abi: 2, hidden: true, reopens: 3, actions: s.codes.length,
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
  checkPreviews(join(directory, 'companions'), ['identity', 'new', 'effects/heart', 'effects/spark'], true);
  checkProactiveImages(join(directory, 'proactive'), mac, s.proactive, manual);
  checkAdoptionImages(join(directory, 'adoption'));
  checkPlayImages(join(directory, 'play'));
  checkRoamImages(join(directory, 'roam'));
  checkLedgeImages(join(directory, 'ledge'));
  checkChainImages(join(directory, 'chain'), mac);
  checkBubbleImages(join(directory, 'bubble'), mac);
  checkCompanionImages(join(directory, 'companion'), mac);
  checkManagementImages(join(directory, 'management'), mac);
  checkDesktopImages(join(directory, 'desktop'));
  if (!mac) checkJournalImages(join(directory, 'desktop-extra'));
  // A compatibility host without system SQLite must still exercise every
  // other gate on the unmodified report before failing here.
  assert.equal(r.native_store, true, 'native_store');
  assert.ok(runtime !== 'wine' && (r.wine === undefined || r.wine === false), 'desktop.runtime requires a native host');
}

// These fixtures use short non-looping clips, with no joins. At the end of a
// performance the first idle frame is visible. An ordinary pat lasts 700 ms.
function replay(action, { event, physical }, still) {
  const sit = event('pose.base');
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
  assert.ok(stage === 'a' || stage === 'b', 'grid stage');
  const grid = pack(`assets/tests/fixtures/grid-${stage}.json`);
  const { m, event, manual, physical } = grid;
  const expanded = stage === 'b';
  fields(m, {
    packId: expanded ? 'a2fdb8b8-7067-4e48-ae20-656887568b95' : '6030aed3-ceea-404d-92da-93ac68652895',
    schema: 6, defaultName: '校验', displayName: '校验', version: expanded ? '1.1.0' : '1.0.0',
    cell: 128, columns: 3, rows: expanded ? 3 : 2, baseline: 112,
  });
  const labels = m.manual.map(item => item.name);
  assert.deepEqual(labels, expanded ? ['闪烁', '变色'] : ['闪烁']);
  const ids = manual.map(a => a.id);
  assert.deepEqual(ids, expanded ? ['blink', 'flash'] : ['blink']);
  const sit = event('pose.base');
  const hold = expanded ? event('drag.hold') : sit;
  assert.equal('drag.hold' in m.events, expanded);
  assert.deepEqual(m.defaults ?? {}, expanded ? { 'touch.part.extra': 'flash' } : {});
  assert.ok(!('touch.part.extra' in m.events), 'explicit default must not be shadowed');
  assert.deepEqual([sit.id, hold.id], ['sit', expanded ? 'hold' : 'sit']);
  const part = (x, y) => hitPart(m.zones[sit.zones], x, y);
  assert.deepEqual([part(0.43, 0.42), part(0.32, 0.72), part(0.68, 0.72)],
    ['face', expanded ? 'extra' : undefined, undefined]);
  const menu = manual.at(-1), face = event('touch.part.face'), pat = event('touch.pat');
  const zone = expanded ? event('touch.part.extra') : pat;
  assert.equal(face, menu);
  assert.equal(event('chat.greet'), menu);
  assert.equal(pat.id, 'tap');
  assert.equal(zone.id, expanded ? 'flash' : 'tap');
  assert.equal(physical(hold.frames[0]), expanded ? 7 : 0);
  const r = readReport(join(directory, 'report.json'));
  checkPreview(r, m);
  fields(r, {
    menu: labels, menu_clip: menu.id, face_clip: face.id, zone_clip: zone.id, end_clip: sit.id,
    hold_tile: physical(hold.frames[0]),
  });
  const probes = { menu, face, zone, reduced: menu };
  if (mac) {
    assert.ok(Number.isFinite(r.ledge_error_104_pt) && r.ledge_error_104_pt >= 0 && r.ledge_error_104_pt <= 1e-6,
      'ledge_error_104_pt');
    fields(r, {
      schema: m.schema, version: m.version, menu_first_clips: ids, reduced_clip: menu.id, greet_clip: event('chat.greet').id,
      can_walk: false, can_run: false, autonomous_moved: false,
      zone_flipped: true, turned_zone_flipped: false, opposite_clip: 'tap', turned_zone_clip: zone.id,
      reunion_clip: '', reunion_day: 1,
    });
    // The first two draws may repeat. Retain the original 25 s count and
    // require the third draw from that same uninterrupted preview.
    const starts = r.autonomous_starts, coverage = r.autonomous_coverage;
    assert.ok(Array.isArray(starts) && starts.length === 2, 'autonomous_starts');
    assert.ok(Array.isArray(coverage) && coverage.length === 3, 'autonomous_coverage');
    assert.deepEqual(coverage.slice(0, 2), starts, 'autonomous_coverage prefix');
    assert.deepEqual(grid.autonomy.map(a => a.id), expanded ? ['tap', 'flash'] : ['tap']);
    assert.deepEqual(new Set(coverage), new Set(grid.autonomy.map(a => a.id)), 'autonomous_coverage clips');
    probes.turned_zone = zone;
    probes.opposite = pat;
  } else {
    fields(r, { speech_queries: 0 });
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
  checkGrid('a', mac);
  checkGrid('b', mac);
  checkDefault(files[0], mac);
}
