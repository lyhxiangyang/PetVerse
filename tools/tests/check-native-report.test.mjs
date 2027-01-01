// Synthetic evidence only. Never read or patch the reports produced by a native run.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdirSync, mkdtempSync, readFileSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { encode, surface } from '../../assets/tools/png.mjs';
import {
  checkAdoptionImages, checkDefault, checkGrid, checkJournalImages, checkPlayImages, checkProactiveImages, proactiveLines,
} from '../check-native-report.mjs';
import { bindings, checkBuiltinPlay } from '../native-pack.mjs';
import { checkBuiltinEvents, events as eventTable } from '../builtin-events.mjs';
import { bubble, bubblePictures } from './bubble-fixtures.mjs';
import { chain, chainPictures } from './chain-fixtures.mjs';
import { companion, companionPictures } from './companion-fixtures.mjs';
import { desktop, desktopPictures } from './desktop-fixtures.mjs';
import { journalPair, journalPictures } from './journal-fixtures.mjs';
import { management, managementPictures } from './management-fixtures.mjs';
import { ledge, pictures, roam, sourceCells } from './roam-fixtures.mjs';

const read = file => JSON.parse(readFileSync(file, 'utf8'));
const framework = read('libs/pet-core/src/speech/zh-CN.json');
const star = read('assets/starmoon/manifest.json');
const qingya = read('assets/qingya/manifest.json');

const range = (start, end) => Array.from({ length: end - start }, (_, i) => start + i);
const commonLife = {
  api: 1, bytes: 48, days: [1, 90, 91, 365, 366, 366], phases: [1, 1, 2, 2, 3, 3],
  reunion_count: 1, reunion_dx: 0, silent_next_ms: 0, hidden_reunion_count: 0,
  other_screen_visible: true, maximized_visible: true, current_fullscreen_hidden: true,
  resumed: true, long_name_fits: true,
};
const speeds = [640, 800, 1100, 1600, 2100];
const travel = [270.97453, 307.41523, 348.72773, 385.42599, 406.00479];
const rise = [81.92, 98, 119.02, 139.90, 152.27];
const duration = [886, 1007, 1162, 1314, 1402];
const bubbles = {
  welcome: 1, replies: [[1, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]],
  buttons_stable: true, long_text_fits: true,
};
const proactive = {
  variants: 6, lines: 36, invitations: 16,
  default_off: true, preview_clean: true, focus_kept: true, manual_untouched: true,
  paused_reading: true, interrupted: true, cooldown_reopened: true, reply_once: true,
  signals_revoked: true, hidden_clean: true, disabled_idle_reads: 0, idle_reads: 2,
  durations_ms: [6000, 15000], unanswered: [1, 1, 2, 0], intervals_ms: [3600000, 10800000, 3600000],
};
const companions = {
  schema: 7, store_version: 5, distinct_instances: true, same_pack: true, reopened_active: true,
  state_isolated: true, stale_input_rejected: true, preview_isolated: true, menu_switch: true,
  framework_speech: true,
};
const adoption = {
  mode: 3, packs: [star.packId, qingya.packId],
  initial_empty: true, cancel_clean: true, can_repick: true, keyboard: true,
  default_names: true, custom_names: true, reopened: true, preferences: true, single_only: true,
  wrong_pack_rejected: true, preview_isolated: true, silent_start: true,
};
const play = {
  api: 1, events: 98, sizes: [96, 104], packs: ['starmoon', 'qingya'],
  ride: true, brake: true, catch: true, place: true, swing: true, release: true,
  echo: true, keyboard: true, cancel: true, reduced: true, stale: true,
};
const common = {
  companions, adoption, play, roam, ledge, chain, bubble, companion, management, native_store: true,
  bubbles, proactive, physical_tiles: 256, transition_tiles: 8, transition_seen: range(207, 215),
  pointer_delay_ms: 0, hover_gate_ms: 200, glide_tail_pt: [35.72233, 35.72233, 38.62977, 38.62977],
  glide_last_quarter: [0.13474, 0.13474, 0.13183, 0.13183],
};
const macReport = {
  ...common, desktop, result: 'passed', profile_reopens: 3, visible_windows_at_exit: 0,
  life: {
    ...commonLife, reunion_clip: 'reunion.play',
    unlock_reunions: {
      darkUnlock: false, deadline: true, fullscreen: false, fullscreenOnUnlock: false, hidden: false,
      hideAfterWake: false, late: false, lockOnly: false, longLock: false, noDisplay: false, paused: false,
      reduced: false, rollback: false, shortSleep: false, sleepAgain: false, unlockFirst: true,
      wakeFirst: true, writeFailure: false,
    },
    reunion_input: ['baseline', 'pending', 'crossing', 'playing', 'dwell', 'pressPending', 'pressPlaying'],
    display_sleep_reunions: [false, false, true],
  },
  sizes_pt: [96, 104], render_scales: [1, 2], actions: range(1, 87),
  atlas_frames: 258, live_tiles: [...range(4, 8), ...range(95, 135)], performance_tiles: range(135, 207),
  performance_reduced_tiles: [140, 153, 165, 177, 189, 201], performance_drag_interruptions: 6,
  autonomous_performances: [22, 23, 24, 25, 26], unique_replies_per_button: [4, 4, 4],
  hover_invite_ms: 1200, highfive_withdraw_ms: 3717, passive_elapsed_ms: 360000, window_source: 'synthetic',
  wall_contact_ms: [253, 253, 242, 242], glide_wall_contact_ms: [780, 780, 719, 719], glide_ledge_catches: 4,
  glide_reach_pt: [508.83118, 508.83118, 517.13325, 517.13325], glide_final_pt_per_second: 176,
  throw_axis_pt_per_second: speeds, throw_reach_pt: travel, throw_rise_pt: rise, throw_flight_ms: duration,
  arc_apex: [524.05356, 562.08], arc_landing: [670.97453, 644], first_floor_activity_ms: 3000,
  assertions: 10, touch_clicks: 1, touch_pixel_samples: 1, transition_presses: 1,
  windowserver_body_hits: 1, windowserver_clear_passes: 1,
};
const winReport = {
  ...common, desktop: { ...desktop, runtime: 'windows' }, passed: true, abi: 2, hidden: true, reopens: 3, actions: 86,
  life: {
    ...commonLife, locked_reunion_count: 1, sweep_kept_reunion: true, hover_interrupted: true, foreground_resumed: true,
  },
  tiles: 258, swatTiles: 4, performanceTiles: 72, replies: 12, panels: 5, clockTestMs: 360000, pngs: 33,
  zoneTouches: 24, transitionTouches: 4, windowLosses: 3, floorSamples: 0, spreadMs: 320, tossMs: 886,
  autonomousShows: 15, firstFloorActivityMs: 3000, flightSamples: 1, flightTicks: 4, glideSpeed: 176,
  throws: speeds.map((speed, i) => ({ speed, travel: travel[i], rise: rise[i], duration: duration[i] })),
  arcApex: [524.05356, 542.08], arcLanding: [670.97453, 624],
};
const macImages = `
  actions actions-qingya adoption adoption-dark edge.climb edge.hang edge.peek-left edge.peek-right h.flutter h.pounce
  h.sneeze h.starplay help help-compact idle.front idle.loaf idle.look idle.rest idle.wash idle.yawn
  interaction interaction-dark interaction-reply interaction-with-pet life live-actions performances pet pet-pat
  play.roll rename run.edge swat touch.highfive touch.hover touch.swat transitions window-follow window-glide
  window-landing window-occluded window-run window-walk`;
const winImages = `
  adoption pet pat chat life glide wall-catch rename help pet-150 look starplay rest peek-left peek-right
  climb hang front loaf hover run pounce swat highfive wash yawn roll flutter sneeze window-landing
  window-moved window-occluded transitions`;

// Synthetic cut corners of different depths and a band of contrasting ink.
const styles = ['cloud', 'ears', 'night', 'note', 'burst', 'mist'];
const colors = [0xffda91ff, 0xffa7ccff, 0x35336aff, 0x80dcc2ff, 0xff8033ff, 0xa7ddffff];
function bubbleImage(index, scale = 1, color = colors[index]) {
  const image = surface(128 * scale, 96 * scale);
  const textColor = styles[index] === 'night' ? 0xfff1ccff : 0x181326ff;
  for (let y = 8 * scale; y < 88 * scale; y++) {
    const edge = Math.min(y - 8 * scale, 88 * scale - 1 - y);
    const margin = 8 * scale + Math.max(0, 6 * (index + 1) * scale - edge);
    for (let x = margin; x < image.width - margin; x++) {
      const ink = y >= 40 * scale && y < 48 * scale && x >= 32 * scale && x < 96 * scale;
      image.data.writeUInt32BE(ink ? textColor : color, 4 * (y * image.width + x));
    }
  }
  return image;
}
const bubblePngs = styles.map((_, i) => encode(bubbleImage(i)));
const lineNames = ['welcome', ...['greet', 'affection', 'joke'].flatMap(group =>
  [1, 2, 3, 4].map(n => `${group}-${n}`))];
// Move a gap in the ink for every line, including ones with identical outlines.
function lineImage(i) {
  const style = [bubbles.welcome, ...bubbles.replies.flat()][i] - 1;
  const image = bubbleImage(style);
  for (let y = 40; y < 48; y++) {
    for (let x = 33 + i * 4; x < 36 + i * 4; x++) {
      image.data.writeUInt32BE(colors[style], 4 * (y * image.width + x));
    }
  }
  return image;
}
const linePngs = lineNames.map((_, i) => encode(lineImage(i)));

// Generate a fixed, independent 36 + 16 set. Seven marks stand in for glyphs,
// so the same theme can have different prompts, replies and a marked preview.
const invitations = [7, 8, 9, 11, 19, 20, 21, 22, 23, 25, 26, 27, 28, 29, 30, 35];
function proactiveImage(n, code = n, scale = 1) {
  const style = n === 1 ? 2 : n === 6 ? 4 : Math.floor((n - 1) / 6);
  const image = bubbleImage(style, scale);
  for (let bit = 0; bit < 7; bit++) {
    const top = code & (1 << bit) ? 27 : 55;
    const left = 33 + bit * 9;
    for (let y = top * scale; y < (top + 7) * scale; y++) {
      for (let x = left * scale; x < (left + 5) * scale; x++) {
        image.data.writeUInt32BE(style === 2 ? 0xfff1ccff : 0x181326ff, 4 * (y * image.width + x));
      }
    }
  }
  return image;
}
const proactivePngs = new Map();
for (const n of range(1, 37)) {
  const key = 'lines/B' + String(n).padStart(2, '0');
  proactivePngs.set(key, encode(proactiveImage(n)));
  if (invitations.includes(n)) proactivePngs.set(key + '-yes', encode(proactiveImage(n, n + 36)));
}
for (const [i, id] of ['B03', 'B07', 'B13', 'B19', 'B26', 'B33'].entries()) {
  proactivePngs.set(styles[i], proactivePngs.get('lines/' + id));
}
proactivePngs.set('accept', proactivePngs.get('lines/B21-yes'));
proactivePngs.set('preview', encode(proactiveImage(3, 91)));

const single = { width: 64, height: 48, close: [30, 17, 5, 8] };
const ask = { ...single, accept: [12, 17, 13, 8], later: [37, 17, 13, 8] };
const layouts = {};
for (const key of proactivePngs.keys()) {
  if (key.startsWith('lines/')) layouts[key.slice(6)] = proactivePngs.has(key + '-yes') ? ask : single;
}
const companionImages = ['identity', 'new', 'effects/heart', 'effects/spark'];

// Two synthetic cards with fixed gutters, a selection fill and transparent margins.
function adoptionImage(selected, width = 384, height = 384) {
  const image = surface(width, height);
  for (let y = 8; y < height - 8; y++) {
    for (let x = 8; x < width - 8; x++) {
      const card = x < width / 2 ? 'starmoon' : 'qingya';
      const inside = y >= 64 && y < 240 && x >= 24 && x < width - 24 && Math.abs(x - width / 2) >= 8;
      const color = inside ? (selected === card ? 0x305a54ff : 0xbaadfaff) : 0xfff9efff;
      image.data.writeUInt32BE(color, 4 * (y * width + x));
    }
  }
  return image;
}
const adoptionPngs = {
  welcome: encode(adoptionImage(null)), starmoon: encode(adoptionImage('starmoon')),
  qingya: encode(adoptionImage('qingya')), compact: encode(adoptionImage('qingya', 288)),
};

// Synthetic theme and state changes independent of the native drawing code.
function playImage(index, width = 288, height = 144) {
  const image = surface(width, height);
  const color = index < 2 ? 0xffeefaff : 0xbde6dfff;
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const u = (x + 0.5) / width, v = (y + 0.5) / height;
      if (u < 0.05 || u > 0.95 || v < 0.05 || v > 0.95) continue;
      const ink = Math.abs(v - 0.5) < 0.25 && Math.abs(u - (index % 2 ? 0.6 : 0.4)) < 0.1;
      image.data.writeUInt32BE(ink ? 0x3b224fff : color, 4 * (y * width + x));
    }
  }
  return image;
}
const playNames = ['star-input', 'star-replay', 'qingya-input', 'qingya-replay'];
const playPngs = playNames.map((_, i) => encode(playImage(i)));
const roamPngs = pictures();
const ledgePngs = pictures(sourceCells('ledge'));
const chainPngs = chainPictures();
const beatPngs = bubblePictures();
const cuePngs = companionPictures();
const guidePngs = { mac: managementPictures(), win: managementPictures(false) };
const desktopPngs = { mac: desktopPictures(), win: desktopPictures(1) };
const journalPngs = journalPictures();

function fixture(t, mac) {
  const dir = mkdtempSync(join(tmpdir(), 'petverse-report-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  const file = join(dir, mac ? 'results.json' : 'report.json');
  const image = surface(2, 2);
  image.data.writeUInt32BE(0xff8844ff, 4);
  const png = encode(image);
  for (const name of (mac ? macImages : winImages).trim().split(/\s+/)) {
    writeFileSync(join(dir, name + '.png'), png);
  }
  mkdirSync(join(dir, 'companions', 'effects'), { recursive: true });
  const companionFile = name => join(dir, 'companions', name + '.png');
  companionImages.forEach((name, i) => writeFileSync(companionFile(name), bubblePngs[i]));
  mkdirSync(join(dir, 'adoption'));
  const adoptionFile = name => join(dir, 'adoption', name + '.png');
  for (const [key, bytes] of Object.entries(adoptionPngs)) writeFileSync(adoptionFile(key), bytes);
  mkdirSync(join(dir, 'play'));
  const playFile = name => join(dir, 'play', name + '.png');
  playNames.forEach((name, i) => writeFileSync(playFile(name), playPngs[i]));
  for (const [group, images] of [['roam', roamPngs], ['ledge', ledgePngs], ['chain', chainPngs],
    ['bubble', beatPngs], ['companion', cuePngs], ['management', mac ? guidePngs.mac : guidePngs.win],
    ['desktop', mac ? desktopPngs.mac : desktopPngs.win]]) {
    mkdirSync(join(dir, group));
    for (const [name, bytes] of images) writeFileSync(join(dir, group, name), bytes);
  }
  if (!mac) {
    mkdirSync(join(dir, 'desktop-extra'));
    for (const [name, bytes] of journalPngs) writeFileSync(join(dir, 'desktop-extra', name), bytes);
  }
  mkdirSync(join(dir, 'bubbles', 'lines'), { recursive: true });
  const bubbleFile = name => join(dir, 'bubbles', name + '.png');
  styles.forEach((name, i) => writeFileSync(bubbleFile(name), bubblePngs[i]));
  const lineFile = name => join(dir, 'bubbles', 'lines', name + '.png');
  lineNames.forEach((name, i) => writeFileSync(lineFile(name), linePngs[i]));
  mkdirSync(join(dir, 'proactive', 'lines'), { recursive: true });
  const proactiveFile = name => join(dir, 'proactive', name + '.png');
  for (const [key, png] of proactivePngs) writeFileSync(proactiveFile(key), png);
  const geometry = join(dir, 'proactive', mac ? 'geometry.json' : 'layout.json');
  writeFileSync(geometry, JSON.stringify({ scale: 2, lines: layouts }));
  const check = (changes = {}) => {
    const bytes = JSON.stringify({ ...(mac ? macReport : winReport), ...changes });
    writeFileSync(file, bytes);
    if (!mac) writeFileSync(join(dir, 'results.json'), bytes);
    checkDefault(file, mac);
  };
  check();
  return { check, dir, png, bubbleFile, lineFile, proactiveFile, companionFile, adoptionFile, playFile, geometry };
}

test('Windows 收藏、首次授权和已授权页在主门槛前逐一核验，缺图或旧开关表不能顶替', t => {
  const { dir, check } = fixture(t, false);
  const file = join(dir, 'desktop-extra', 'star-consent.png');
  unlinkSync(file);
  assert.throws(() => check({ native_store: false }), /star-consent/);
  writeFileSync(file, journalPair('star', 'old')[0]);
  assert.throws(() => check(), /star-consent/);
});

test('Windows 三页图允许缩放和文字位置差异，拒绝错页、重复、明暗互替与旧四开关', t => {
  const dir = mkdtempSync(join(tmpdir(), 'petverse-journal-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  const put = (name, bytes) => writeFileSync(join(dir, name + '.png'), bytes);
  for (const [name, bytes] of journalPictures(1.5, 2)) writeFileSync(join(dir, name), bytes);
  checkJournalImages(dir);
  for (const [name, bytes] of journalPngs) writeFileSync(join(dir, name), bytes);
  const original = name => journalPngs.get(name + '.png');
  const pair = (name, images) => {
    put(name, images[0]);
    put(name + '-dark', images[1]);
  };
  const saved = name => [original(name), original(name + '-dark')];
  for (const [a, b] of [['star-collection', 'star-consent'], ['star-consent', 'star-memory'],
    ['qingya-collection', 'qingya-memory']]) {
    pair(a, saved(b));
    pair(b, saved(a));
    assert.throws(() => checkJournalImages(dir), /journal|star-|qingya-/);
    pair(a, saved(a));
    pair(b, saved(b));
  }
  for (const [dest, source] of [['star-consent', 'star-memory'], ['star-consent-dark', 'star-memory-dark'],
    ['star-collection', 'star-collection-dark'], ['qingya-memory-dark', 'qingya-memory'],
    ['qingya-collection-dark', 'star-collection-dark']]) {
    put(dest, original(source));
    assert.throws(() => checkJournalImages(dir), /star-|qingya-/);
    put(dest, original(dest));
  }
  pair('qingya-consent', saved('star-consent'));
  assert.throws(() => checkJournalImages(dir), /portrait/);
  pair('qingya-consent', saved('qingya-consent'));
  for (const [page, what] of [['collection', 'old'], ['collection', 'star'], ['collection', 'explore'],
    ['consent', 'portrait'], ['consent', 'grant'], ['consent', 'early'], ['memory', 'share'],
    ['memory', 'counts'], ['memory', 'forget'], ['memory', 'close']]) {
    const name = 'star-' + page;
    const bad = journalPair('star', what === 'old' ? 'old' : page, 1, what);
    for (const i of [0, 1]) {
      const variant = name + (i ? '-dark' : '');
      put(variant, bad[i]);
      assert.throws(() => checkJournalImages(dir), new RegExp(variant));
      put(variant, original(variant));
    }
  }
  checkJournalImages(dir);
});

test('宿主和锁文件为 0.18.0，星月与晴芽分别为 0.14.0 和 1.6.0', () => {
  assert.equal(star.version, '0.14.0');
  assert.equal(qingya.version, '1.6.0');
  const lock = read('package-lock.json');
  for (const item of [read('package.json'), lock, lock.packages['']]) {
    assert.equal(item.version, '0.18.0');
  }
  for (const file of ['libs/pet-core/Cargo.toml', 'Cargo.lock']) {
    assert.match(readFileSync(file, 'utf8'), /^name = "pet_core"\r?\nversion = "0\.18\.0"\r?$/m, file);
  }
  for (const [pack, digest] of [
    ['starmoon', 'a4b8c6afb8da54dee33b2401c50eb6f7847e5bcae03216de0c285bf3e0978677'],
    ['qingya', '54ec92f5d02b6ed077aa0991de068b9301280a6b2397f1e3b99fd41f4e2276a2'],
  ]) {
    const manifest = readFileSync(join('assets', pack, 'manifest.json'));
    assert.equal(createHash('sha256').update(manifest).digest('hex'), digest, pack);
    const images = JSON.parse(manifest).sha256;
    for (const name of ['atlas.png', 'portrait.png']) {
      assert.equal(createHash('sha256').update(readFileSync(join('assets', pack, name))).digest('hex'),
        images[name], pack + '/' + name);
    }
  }
});

test('C 头保留 ABI 2、102 个非零事件和全部 55 个入口，Desktop v1 只新增 3 个入口', () => {
  const header = readFileSync('libs/contracts/pet_core.h', 'utf8');
  const macros = Object.fromEntries([...header.matchAll(/^#define\s+(PV_\w+)\s+(0x[0-9a-fA-F]+|\d+)u\b/gm)]
    .map(([, name, code]) => [name, Number(code)]));
  assert.equal(macros.PV_ABI_VERSION, 2);
  assert.equal(macros.PV_PACK_API_VERSION, 6);
  assert.equal(macros.PV_PACK_SCHEMA, 7);
  assert.equal(macros.PV_LIFE_API_VERSION, 1);
  assert.equal(macros.PV_PROACTIVE_API_VERSION, 2);
  assert.equal(macros.PV_ECHO_API_VERSION, play.api);
  assert.equal(macros.PV_LEDGE_API_VERSION, ledge.api);
  assert.deepEqual([macros.PV_FLAG_LEDGE_DUE, macros.PV_FLAG_CROSS_AIR], [0x200000, 0x400000]);
  for (const [prefix, names, start] of [
    ['', 'STATE ENABLE FIXTURE RESET SAMPLE MISS OPEN LEFT RIGHT VERIFY AIR CANCEL', 1],
    ['PHASE_', 'IDLE MENU READY DUE AIR CORNER POINT POINT_DUE', 0], ['DIR_', 'LEFT RIGHT', 1],
  ]) {
    for (const [i, name] of names.split(' ').entries()) {
      const key = 'PV_LEDGE_' + prefix + name;
      assert.equal(macros[key], start + i, key);
    }
  }
  assert.match(header, /^uint32_t pv_ledge_api_version\(void\);/m);
  assert.match(header, /^int32_t pv_ledge\(void \*ctx, uint64_t epoch, uint64_t token, uint32_t op,\s+const PvWindow \*rows, uint32_t count, PvLedgeState \*out\);/m);
  assert.match(header, /^int32_t pv_ledge_pair\(const PvPack \*pack, uint32_t event, uint32_t cells\[2\]\);/m);
  assert.equal(macros.PV_CHAIN_API_VERSION, chain.api);
  for (const [prefix, names, start] of [
    ['', 'STATE ENABLE PRESENT DISMISS RESET', 0],
    ['PHASE_', 'IDLE READY SHOWN', 0], ['MARK_', 'FEATHER STAR DROP RIPPLE RING', 1],
  ]) {
    for (const [i, name] of names.split(' ').entries()) {
      const key = 'PV_CHAIN_' + prefix + name;
      assert.equal(macros[key], start + i, key);
    }
  }
  assert.match(header, /^uint32_t pv_chain_api_version\(void\);/m);
  assert.match(header, /^int32_t pv_chain\(void \*ctx, uint64_t epoch, uint64_t token, uint32_t op,\s+const PvFrameEx \*displayed, PvChainState \*out\);/m);
  assert.equal(macros.PV_BUBBLE_API_VERSION, bubble.api);
  for (const [names, codes] of [
    ['OPEN BEGIN RELEASE FIXED WIND RESET CLOSE STATE', range(1, 9)],
    ['CLOSED IDLE BLOWING WAIT_WIND LIFTING POPPING READY', range(0, 7)],
    ['AVAILABLE CAN_OPEN CAN_BLOW CAN_WIND REDUCED HOLD_EXPIRED', [1, 2, 4, 8, 16, 32]],
  ]) {
    assert.deepEqual(names.split(' ').map(name => macros['PV_BUBBLE_' + name]), codes);
  }
  assert.match(header, /^uint32_t pv_bubble_api_version\(void\);/m);
  assert.match(header, /^int32_t pv_bubble\(void \*ctx, uint64_t epoch, uint64_t token, uint32_t round,\s+uint32_t op, PvBubbleState \*out\);/m);
  assert.equal(macros.PV_COMPANION_API_VERSION, companion.api);
  assert.deepEqual(['STATE', 'ENABLE', 'FIXTURE', 'CANCEL', 'PRESS'].map(s => macros['PV_COMPANION_' + s]), range(1, 6));
  assert.deepEqual(['CROSS', 'BUBBLE', 'RHYTHM'].map(s => macros['PV_COMPANION_' + s]), [1, 2, 4]);
  const phases = ['IDLE', 'BUBBLE_OFFER', 'BUBBLE_HELD', 'BUBBLE_LIFT', 'BUBBLE_POP', 'RHYTHM_DEMO',
    'RHYTHM_OFFER', 'RHYTHM_HELD', 'RHYTHM_LISTEN', 'RHYTHM_REPLY'];
  assert.deepEqual(phases.map(s => macros['PV_COMPANION_PHASE_' + s]), range(0, 10));
  assert.match(header, /^uint32_t pv_companion_api_version\(void\);/m);
  assert.match(header, /^int32_t pv_companion\(void \*ctx, uint64_t epoch, uint64_t token, uint32_t op,\s+uint32_t arg, const PvFrameEx \*displayed, double u, double v,\s+PvCompanionState \*out\);/m);
  assert.equal(macros.PV_DESKTOP_API_VERSION, 1);
  for (const [names, codes] of [
    ['STATE ENABLE FIXTURE SAMPLE RESET SET TALK FIRST SECOND DISMISS EXPLORE CORRECT FORGET', range(1, 14)],
    ['QUIET DAILY ENV TRIPS MEMORY SHARE DEFAULT', [1, 2, 4, 8, 16, 32, 15]],
    ['FRESH READY RISK PRECISE TYPING PAUSE BEAT IME SECURE MINIMIZED CLOSED', range(0, 11).map(i => 2 ** i)],
    ['ENABLED SAFE EXACT HIDE CHOICES DIRTY CONTEXT PENDING', range(0, 8).map(i => 2 ** i)],
    ['IDLE LOOK WALK REST AVOID ACTIVITY REACT QUESTION REPLY AWAY RETURN GIFT KEEP REUNION ANNIVERSARY', range(0, 15)],
    ['NONE NEAR WRITING TIDY STUDY GAME NAP MISHAP MOVE STOP SHRINK GONE SWITCH CORNER STROKE REPEAT TRIP BOND SPACE CLOSE', range(0, 20)],
    ['AUTO CALM PLAY STAR LEAF LETTER LINE LABEL_A LABEL_B ITEM_NAME TEXT_CAPACITY', [0, 1, 2, 1, 2, 3, 1, 2, 3, 4, 512]],
  ]) {
    assert.deepEqual(names.split(' ').map(name => macros['PV_DESK_' + name]), codes, names);
  }
  assert.match(header, /^uint32_t pv_desktop_api_version\(void\);/m);
  assert.match(header, /^int32_t pv_desktop\(void \*ctx, uint64_t epoch, uint32_t op, const PvDesktopInput \*input,\s+const PvWindow \*windows, uint32_t count, PvDesktopState \*out\);/m);
  assert.match(header, /^uint32_t pv_desktop_text\(void \*ctx, uint64_t epoch, uint64_t token, uint32_t field,\s+uint32_t index, char \*buf, uint32_t capacity\);/m);
  const events = Object.keys(macros).filter(name => name.startsWith('PV_EVT_') && name !== 'PV_EVT_NONE');
  assert.equal(events.length, chain.events);
  assert.equal(new Set(events.map(key => macros[key])).size, chain.events);
  assert.equal(macros.PV_EVT_NONE, 0);
  assert.ok(events.every(key => macros[key] !== 0));
  assert.equal(eventTable.length, chain.events);
  for (const [code, key] of eventTable) {
    assert.equal(macros['PV_EVT_' + key.toUpperCase().replaceAll('.', '_')], code, key);
  }
  assert.deepEqual([macros.PV_ROAM_READY, macros.PV_ROAM_BUSY, macros.PV_ROAM_FRESH, macros.PV_ROAM_FAILED],
    [1, 2, 3, 4]);
  assert.deepEqual([macros.PV_FLAG_SCENE_DUE, macros.PV_FLAG_ROAM_AIR], [0x80000, 0x100000]);
  assert.match(header, /^int32_t pv_roam_scene\(void \*ctx, uint64_t epoch, uint32_t op, const PvWindow \*windows, uint32_t count\);/m);
  const api = new Set([...header.matchAll(/^\w+\s+(pv_\w+)\(/gm)].map(match => match[1]));
  assert.equal(api.size, 58);
  const names = `
    version close name bounds windows roam_scene support drag cancel_drag release_2d command
    pack_api_version pack_create pack_is_bundled pack_uses_tile pack_close pack_text pack_capability
    local_identity open_pack_ex identity list_instances adopt adopt_new select_instance rename speech_text
    reply_ex step_v2 perform probe_touch_v2 probe_intent commit_touch cancel_touch echo_api_version echo
    play_reset life_api_version life_sync life_snapshot proactive_api_version proactive_state proactive_set
    proactive_event proactive_text proactive_preview ledge_api_version ledge ledge_pair chain_api_version chain
    bubble_api_version bubble companion_api_version companion`.trim().split(/\s+/);
  assert.equal(names.length, 55);
  const expected = [...names, 'desktop_api_version', 'desktop', 'desktop_text'];
  assert.deepEqual(api, new Set(expected.map(name => 'pv_' + name)));
});

test('双包 102 码逐项检查直绑和动作号，区分部位和菜单入口', () => {
  for (const pack of [star, qingya]) {
    checkBuiltinEvents(pack);
    assert.equal(Object.keys(pack.events).length, 104);
    for (const key of Object.keys(pack.events)) {
      const events = { ...pack.events, [key]: key === 'pose.base' ? 'drag.hold' : pack.events['pose.base'] };
      assert.throws(() => checkBuiltinEvents({ ...pack, events }), key);
    }
    assert.throws(() => checkBuiltinEvents({ ...pack, manual: pack.manual.toReversed() }), /manual action codes/);
    assert.throws(() => checkBuiltinEvents({ ...pack, defaults: { 'idle.look': pack.events['idle.look'] } }));
    const action = bindings(pack).event('pose.base');
    const still = { ...action, frames: action.frames.map(() => action.frames[0]), reduced: action.frames[1] };
    const actions = pack.actions.with(pack.actions.indexOf(action), still);
    assert.throws(() => checkBuiltinEvents({ ...pack, actions }), /distinct cells/);
  }
});

test('两包新动作须按原顺序直绑完整，还原落点、摆动和回演收势', () => {
  for (const [pack, start] of [[star, 32], [qingya, 33]]) {
    checkBuiltinPlay(pack);
    // Keep all of the original play beats. The six roam clips have separate timing tests.
    for (let i = start; i < (pack === star ? 43 : 46); i++) {
      const action = pack.actions[i];
      const events = { ...pack.events, [action.id]: undefined };
      assert.throws(() => checkBuiltinPlay({ ...pack, events }), /direct binding/);
      for (const bad of [{ id: 'alias' }, { ms: [180] }, { loop: true }, { frames: [0] }, { reduced: 999 }]) {
        const actions = pack.actions.with(i, { ...action, ...bad });
        assert.throws(() => checkBuiltinPlay({ ...pack, actions }), new RegExp(action.id));
      }
    }
  }
});

test('外包可省乘窗、摆动和整组三拍，显式默认也参与三拍成组检查', () => {
  const events = { ...star.events };
  for (const id of ['ride.left', 'ride.right', 'ride.up', 'ride.down', 'ride.stop', 'drag.swing']) delete events[id];
  const echo = ['echo.first', 'echo.second', 'echo.third'];
  for (const id of echo) delete events[id];
  bindings({ ...star, events });
  for (const key of echo) {
    const defaults = { [key]: key };
    assert.throws(() => bindings({ ...star, events, defaults }), /incomplete echo/);
    const direct = { ...star.events };
    delete direct[key];
    assert.throws(() => bindings({ ...star, events: direct }), /incomplete echo/);
    assert.equal(bindings({ ...star, events: direct, defaults }).event(key).id, key);
  }
});

test('真实清单必须分开包身份、动作、框架语料与本机权限', () => {
  const packs = [star, qingya, ...['a', 'b'].map(stage => read(`assets/tests/fixtures/grid-${stage}.json`))];
  assert.equal(new Set(packs.map(m => m.packId)).size, 4);
  for (const pack of packs) {
    bindings(pack);
    for (const schema of [undefined, 3, 4, 5, 8, '5', '6', '7', true]) assert.throws(() => bindings({ ...pack, schema }), /schema/);
    for (const packId of [undefined, 'test.grid', pack.packId.toUpperCase(), '6030aed3-ceea-304d-92da-93ac68652895',
      '6030aed3-ceea-404d-12da-93ac68652895']) assert.throws(() => bindings({ ...pack, packId }));
    for (const field of ['id', 'welcome', 'welcomeBubble', 'replies', 'proactive', 'help', 'autonomy',
      'reunion', 'permissions', 'temperament', 'instance_id']) {
      assert.throws(() => bindings({ ...pack, [field]: true }), new RegExp(field));
    }
    for (const [key, extra] of [['manual', { label: '测试' }], ['actions', { legacyAction: 1 }],
      ['actions', { text: '测试' }], ['actions', { reward: 100 }]]) {
      const items = pack[key].with(0, { ...pack[key][0], ...extra });
      assert.throws(() => bindings({ ...pack, [key]: items }), /unexpected pack field/);
    }
  }
});

test('框架按编号提供主动语料，固定六条独白试看与六张代表图来自不同途径', () => {
  const { event } = bindings(star);
  const expected = proactiveLines(framework, event);
  const check = lines => proactiveLines({ ...framework, proactive: { lines } }, event);
  assert.deepEqual(check(expected.toReversed()), expected);
  assert.throws(() => check(expected.with(0, { ...expected[0], text: '新句子' })), /speech changed/);
  assert.deepEqual(styles.map(style => expected.find(x => x.example && x.bubble === style).id),
    ['B03', 'B10', 'B01', 'B24', 'B06', 'B33']);
  for (const lines of [undefined, {}, expected.slice(1), [...expected, expected[0]]]) {
    assert.throws(() => check(lines), /lines/);
  }
  for (const version of [0, 1, 2, '1', true]) {
    assert.throws(() => proactiveLines({ proactive: { ...framework.proactive, version } }, event), /fields/);
  }
  for (const [n, change] of [
    [1, { topic: 'night' }], [1, { bubble: 'cloud' }], [6, { bubble: 'cloud' }], [6, { pose: 'base' }],
    [2, { clip: 'touch.pat' }], [3, { event: 'idle.look' }],
    [7, { example: true }], [10, { example: false }], [24, { mind: 'calm' }], [33, { text: '{name}' }],
    [19, { invite: { ...expected[18].invite, event: 'answer.tidy' } }],
    [1, { id: 'B02' }], [2, { id: 'B2' }], [3, { example: 1 }], [7, { bubble: 'cloud' }],
    [8, { invite: null }], [9, { invite: { ...expected[8].invite, later: expected[8].invite.accept } }],
    [10, { invite: expected[8].invite }], [11, { invite: { ...expected[10].invite, reply: ' ' } }],
    [13, { when: 'settled' }], [20, { text: expected[0].text }], [25, { minDay: 1 }],
    [26, { invite: { ...expected[25].invite, clip: 'idle.wash' } }], [30, { minDay: 91 }],
    [35, { example: true }], [36, { topic: 'quiet' }],
  ]) {
    const lines = expected.with(n - 1, { ...expected[n - 1], ...change });
    assert.throws(() => check(lines));
  }
  for (const change of [{ loop: true }, { fps: 1 }]) {
    const actions = star.actions.map(a => a.id === 'touch.pat' ? { ...a, ...change } : a);
    const pack = { ...star, actions };
    if (change.loop) assert.throws(() => bindings(pack), /touch.pat loop/);
    else assert.throws(() => proactiveLines(framework, bindings(pack).event), /B07/);
    // Also reach the speech check when the shared touch effect fails first.
    const changed = key => key === 'answer.cozy' ? { ...event(key), ...change } : event(key);
    assert.throws(() => proactiveLines(framework, changed), /B07/);
  }
  for (const clip of [undefined, 'idle.wash']) {
    const altered = structuredClone(star);
    if (clip) altered.events['answer.spark'] = clip;
    else delete altered.events['answer.spark'];
    assert.equal(bindings(altered).event('idle.play').id, 'h.starplay');
    assert.throws(() => proactiveLines(framework, bindings(altered).event));
  }
});

test('晴芽独立核对十六项邀请，替代动作、过长时序和循环片段无效', () => {
  const check = pack => proactiveLines(framework, bindings(pack).event, pack.packId);
  const invites = check(qingya).filter(line => line.invite);
  assert.equal(invites.length, 16);
  assert.equal(new Set(invites.map(line => line.invite.event)).size, 12);
  for (const { invite } of invites) {
    const m = structuredClone(qingya);
    const clip = m.events[invite.event];
    delete m.events[invite.event];
    assert.throws(() => check(m), /missing event/);
    m.events[invite.event] = 'wave';
    assert.throws(() => check(m), /answer binding/);
    m.events[invite.event] = clip;
    const a = m.actions.find(action => action.id === clip);
    a.loop = true;
    assert.throws(() => check(m), /non-looping clip|idle\..* loop/);
    delete a.loop;
    delete a.fps;
    a.ms = a.frames.map(() => 2001);
    assert.throws(() => check(m), /clip duration/);
  }
  assert.throws(() => proactiveLines(framework, bindings(qingya).event, star.packId), /B07/);
});

for (const [stage, mac] of [['a', false], ['b', false], ['a', true], ['b', true]]) {
  test(`${mac ? 'macOS' : 'Windows'} 网格 ${stage} 读取框架欢迎和招呼，支持手动试看且无授权和唤醒`, t => {
    const dir = mkdtempSync(join(tmpdir(), 'petverse-grid-'));
    t.after(() => rmSync(dir, { recursive: true, force: true }));
    const expanded = stage === 'b';
    const clip = expanded ? 'flash' : 'blink';
    const tiles = expanded ? [6, 6, 6, 6, 1, 1, 1, 1, 8, 8, 6, 6, 6, 6, 0] :
      [4, 4, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 0, 0, 0];
    const tap = [3, 3, 3, 3, 3, 2, 2, 2, 2, 3, 3, 3, 3, 0, 0];
    const report = {
      passed: true, id: expanded ? 'a2fdb8b8-7067-4e48-ae20-656887568b95' : '6030aed3-ceea-404d-92da-93ac68652895',
      default_name: '校验', cell: 128, columns: 3, rows: expanded ? 3 : 2,
      welcome_text: framework.welcome, greet_reply: framework.replies.greet[0].text,
      proactive_available: false, proactive_options: 0, proactive_wake: 0, examples_drawn: 1,
      baseline: 112, menu: expanded ? ['闪烁', '变色'] : ['闪烁'], welcome_bubble: 1, greet_bubble: 1,
      samples_ms: [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400],
      menu_clip: clip, face_clip: clip, zone_clip: expanded ? clip : 'tap', end_clip: 'sit',
      hold_tile: expanded ? 7 : 0, alpha_hit: true, corner_passthrough: true, ledge_error_pt: 0,
      menu_tiles: tiles, face_tiles: tiles, reduced_tiles: [...Array(14).fill(expanded ? 8 : 5), 0],
      zone_tiles: expanded ? tiles : tap,
    };
    if (!mac) report.speech_queries = 0;
    if (mac) {
      const next = expanded ? [70, 11, 10, 1, 130, 21, 20, 1, 90, 1, 110, 81, 80, 1, 250] :
        [60, 1, 120, 111, 110, 1, 140, 121, 120, 31, 30, 1, 80, 1, 250];
      const tapNext = [125, 66, 65, 56, 55, 71, 70, 51, 50, 86, 85, 56, 55, 101, 100];
      const clips = [...Array(14).fill(clip), 'sit'], taps = Array(15).fill('tap');
      Object.assign(report, {
        schema: 6, version: expanded ? '1.1.0' : '1.0.0', menu_first_clips: expanded ? ['blink', 'flash'] : ['blink'],
        reduced_clip: clip, ledge_error_104_pt: 0,
        greet_clip: clip, can_walk: false, can_run: false, autonomous_moved: false,
        autonomous_starts: ['tap', expanded ? 'flash' : 'tap'],
        autonomous_coverage: ['tap', expanded ? 'flash' : 'tap', 'tap'],
        zone_flipped: true, turned_zone_flipped: false, reunion_clip: '', reunion_day: 1,
        menu_clips: clips, face_clips: clips, menu_next_ms: next, face_next_ms: next, reduced_clips: clips,
        reduced_next_ms: [250, 250, 250, 250, 250, 221, 220, 201, 200, 111, 110, 81, 80, 1, 0],
        zone_clips: expanded ? clips : taps, zone_next_ms: expanded ? next : tapNext,
        turned_zone_clip: report.zone_clip, turned_zone_tiles: report.zone_tiles,
        turned_zone_clips: expanded ? clips : taps, turned_zone_next_ms: expanded ? next : tapNext,
        opposite_clip: 'tap', opposite_tiles: tap, opposite_clips: taps, opposite_next_ms: tapNext,
      });
    }
    const image = surface(96, 96);
    for (let y = 12; y < 84; y++) {
      for (let x = 18; x < 78; x++) image.data.writeUInt32BE(expanded ? 0x638feeff : 0xff7751ff, 4 * (96 * y + x));
    }
    for (const file of ['menu.png', 'face.png']) writeFileSync(join(dir, file), encode(image));
    const check = changes => {
      writeFileSync(join(dir, 'report.json'), JSON.stringify({ ...report, ...changes }));
      checkGrid(stage, mac, dir);
    };
    check();
    check({ examples_drawn: 6 });
    for (const [key, invalid] of Object.entries({
      id: ['test.grid', star.packId, report.id.toUpperCase()],
      welcome_bubble: [0, 2, '1', true], greet_bubble: [0, 2, '1', true],
      welcome_text: ['测试', true, report.greet_reply], greet_reply: ['校验扩展', report.welcome_text, ''],
      proactive_available: [0, 'false', true], proactive_options: [false, '0', 1], proactive_wake: [false, '0', 1],
      examples_drawn: [0, -1, 0.5, true, '1', 2 ** 53], hold_tile: [expanded ? 0 : 7],
      samples_ms: [report.samples_ms.slice(1)], zone_tiles: [expanded ? tap : tiles],
      menu_tiles: [tiles.with(4, 99)], reduced_tiles: [tiles], face_tiles: [tap],
      ...(mac ? { schema: [5, 7, '6'], zone_flipped: [false, 1], turned_zone_flipped: [true, 0],
        reunion_clip: ['tap', 'reunion.calm'], reunion_day: [0, true], opposite_tiles: [tiles], greet_clip: ['tap'],
        turned_zone_tiles: [tap.with(1, 99)], menu_next_ms: [report.menu_next_ms.with(1, 0)] } :
        { speech_queries: [false, 1, '0'] }),
    })) {
      for (const value of [undefined, null, ...invalid]) {
        assert.throws(() => check({ [key]: value }), new RegExp(key));
      }
    }
    if (mac) {
      const sequence = coverage => ({ autonomous_starts: coverage.slice(0, 2), autonomous_coverage: coverage });
      for (const starting of [undefined, null, 'tap', ['tap'], ['tap', 'tap', 'tap']]) {
        assert.throws(() => check({ autonomous_starts: starting }), /autonomous_starts/);
      }
      for (const coverage of [undefined, null, 'tap', [...report.autonomous_coverage, 'tap'], report.autonomous_starts]) {
        assert.throws(() => check({ autonomous_coverage: coverage }), /autonomous_coverage/);
      }
      assert.throws(() => check({ autonomous_moved: true }), /autonomous_moved/);
      for (const i of [0, 1, 2]) {
        assert.throws(() => check(sequence(report.autonomous_coverage.with(i, 'blink'))), /coverage clips/);
      }
      if (expanded) {
        for (const [first, other] of [['tap', 'flash'], ['flash', 'tap']]) {
          check(sequence([first, first, other]));
          check(sequence([first, other, other]));
          check(sequence([first, other, first]));
          assert.throws(() => check(sequence([first, first, first])), /coverage clips/);
          assert.throws(() => check({ ...sequence([first, first, other]), autonomous_starts: [first, other] }),
            /coverage prefix/);
        }
      } else assert.throws(() => check(sequence(['tap', 'tap', 'flash'])), /coverage clips/);
      assert.throws(() => check({ turned_zone_clip: undefined, greet_reply: undefined }));
    }
  });
}

test('鼓面四图只允许指定文件和 extra 子目录，尺寸边界含端点', t => {
  const { dir, playFile } = fixture(t, true);
  const folder = join(dir, 'play');
  const verify = () => checkPlayImages(folder);
  mkdirSync(join(folder, 'extra'));
  writeFileSync(join(folder, 'extra', 'dark.png'), playPngs[0]);
  const file = playFile(playNames[0]);
  writeFileSync(file, Buffer.alloc(8 * 1024 * 1024 + 1));
  assert.throws(verify, /oversized play image/);
  for (const [w, h] of [[210, 104], [1280, 1024]]) {
    writeFileSync(file, encode(playImage(0, w, h)));
    verify();
  }
  for (const [w, h] of [[209, 144], [288, 103], [1281, 144], [288, 1025]]) {
    writeFileSync(file, encode(playImage(0, w, h)));
    assert.throws(verify, /star-input\.png.*play dimensions/);
  }
  writeFileSync(file, playPngs[0]);
  for (const extra of ['duplicate.PNG', 'unused.json']) {
    writeFileSync(join(folder, extra), playPngs[0]);
    assert.throws(verify, /unexpected play files/);
    rmSync(join(folder, extra));
  }
  rmSync(join(folder, 'extra'), { recursive: true });
  writeFileSync(join(folder, 'extra'), playPngs[0]);
  assert.throws(verify, /invalid play extra/);
});

test('鼓面实绘不得通过目录或文件链接替代', t => {
  const { dir, playFile } = fixture(t, false);
  const folder = join(dir, 'play');
  const verify = () => checkPlayImages(folder);
  // Windows junctions don't require the file symlink privilege.
  if (process.platform !== 'win32') {
    const file = playFile(playNames[0]), saved = join(dir, 'saved.png');
    renameSync(file, saved);
    symlinkSync(saved, file);
    assert.throws(verify, /missing regular play image/);
    unlinkSync(file);
    renameSync(saved, file);
  }
  symlinkSync(join(dir, 'adoption'), join(folder, 'extra'), 'junction');
  assert.throws(verify, /invalid play extra/);
  unlinkSync(join(folder, 'extra'));
  renameSync(folder, join(dir, 'other'));
  symlinkSync(join(dir, 'other'), folder, 'junction');
  assert.throws(verify, /play directory/);
});

for (const [name, mac] of [['macOS', true], ['Windows', false]]) {
  test(name + ' 六阶段桌面陪伴须独立取证，兼容层不得计为原生通过', t => {
    const { check, dir } = fixture(t, mac);
    const host = (mac ? macReport : winReport).desktop;
    assert.throws(() => check({ desktop: undefined, nested: { desktop: host } }), /desktop object/);
    assert.throws(() => check({ desktop: { ...host, runtime: mac ? 'windows' : 'macos' } }), /desktop\.runtime/);
    assert.throws(() => check({ desktop: { ...host, exact_frames: 1 } }), /desktop\.exact_frames/);
    assert.throws(() => check({ desktop: { ...host, stale: 0 }, native_store: false }), /desktop\.stale/);
    assert.throws(() => check({ wine: true }), /native host/);
    const compat = { desktop: { ...host, runtime: 'wine' } };
    assert.throws(() => check(compat), /desktop\.runtime/);
    const file = join(dir, 'desktop', 'qingya-reply.png');
    writeFileSync(file, readFileSync(join(dir, 'desktop', 'qingya-ask.png')));
    assert.throws(() => check({ native_store: false, ...(mac ? {} : compat) }), /qingya-reply.*too similar/);
    unlinkSync(file);
    assert.throws(() => check({ native_store: false }), /qingya-reply.*missing/);
  });

  test(name + ' 正式管理必须独立取证，拒绝用 LOCAL、包预览或其它入口代替', t => {
    const { check, dir } = fixture(t, mac);
    assert.throws(() => check({ management: undefined, nested: { management } }), /management object/);
    for (const other of [companions, adoption, play, companion, { menu: star.manual }]) {
      assert.throws(() => check({ management: other }), /management\.items/);
    }
    assert.throws(() => check({ management: { ...management, no_play: false }, native_store: false }),
      /management\.no_play/);
    const file = join(dir, 'management', mac ? 'qingya-308.png' : 'qingya-150.png');
    unlinkSync(file);
    assert.throws(() => check({ native_store: false }), /missing management image/);
    if (process.platform !== 'win32') {
      const main = join(dir, mac ? 'results.json' : 'report.json');
      const saved = join(dir, 'saved.json');
      renameSync(main, saved);
      symlinkSync(saved, main);
      assert.throws(() => checkDefault(main, mac), /regular native report/);
    }
  });

  test(name + ' 主报告顶层须有完整 roam，兼容层也须在存储校验前核验八张图', t => {
    const { dir, check } = fixture(t, mac);
    assert.throws(() => check({ roam: undefined, nested: { roam } }), /roam object/);
    assert.throws(() => check({ roam: { ...roam, events: 82 } }), /roam\.events/);
    for (const key of Object.keys(roam)) {
      assert.throws(() => check({ roam: { ...roam, [key]: false } }), new RegExp('roam\\.' + key));
    }
    for (const [file, data] of roamPngs) {
      const path = join(dir, 'roam', file);
      rmSync(path);
      assert.throws(() => check({ native_store: false }), new RegExp(file));
      writeFileSync(path, data);
    }
  });

  test(name + ' 主报告独立要求 ledge 和二十张原生图，缺图须在存储校验前定位', t => {
    const { dir, check } = fixture(t, mac);
    assert.throws(() => check({ ledge: undefined, nested: { ledge } }), /ledge object/);
    assert.throws(() => check({ ledge: { ...ledge, events: 88 } }), /ledge\.events/);
    for (const key of Object.keys(ledge)) {
      assert.throws(() => check({ ledge: { ...ledge, [key]: false } }), new RegExp('ledge\\.' + key));
    }
    assert.equal(ledgePngs.size, 20);
    for (const [file, data] of ledgePngs) {
      const path = join(dir, 'ledge', file);
      rmSync(path);
      assert.throws(() => check({ native_store: false }), new RegExp(file));
      writeFileSync(path, data);
    }
  });

  test(name + ' 接龙报告与八图缺一不可，先验真帧和提示，最后才判定系统 SQLite', t => {
    const { dir, check } = fixture(t, mac);
    assert.throws(() => check({ chain: undefined, nested: { chain } }), /chain object/);
    for (const key of Object.keys(chain)) {
      assert.throws(() => check({ chain: { ...chain, [key]: false } }), new RegExp('chain\\.' + key));
    }
    assert.equal(chainPngs.size, 8);
    for (const [file, data] of chainPngs) {
      const path = join(dir, 'chain', file);
      unlinkSync(path);
      assert.throws(() => check({ native_store: false }), new RegExp(file));
      writeFileSync(path, data);
    }
    assert.throws(() => check({ native_store: false }), /native_store/);
  });

  test(name + ' 泡泡与对白独立验收，旧版报告、缺任意一拍或缺系统 SQLite 均不可通过', t => {
    const { dir, check } = fixture(t, mac);
    assert.throws(() => check({ bubble: undefined, nested: { bubble } }), /bubble object/);
    assert.throws(() => check({ bubble: bubbles }), /bubble\.api/);
    for (const [group, report] of Object.entries({ roam, ledge, chain, bubble })) {
      assert.throws(() => check({ [group]: { ...report, events: 100 } }), new RegExp(group + '\\.events'));
    }
    for (const key of Object.keys(bubble)) {
      assert.throws(() => check({ bubble: { ...bubble, [key]: false } }), new RegExp('bubble\\.' + key));
    }
    assert.equal(beatPngs.size, 8);
    for (const [file, data] of beatPngs) {
      const path = join(dir, 'bubble', file);
      unlinkSync(path);
      assert.throws(() => check({ native_store: false }), new RegExp(file));
      writeFileSync(path, data);
    }
    assert.throws(() => check({ native_store: false }), /native_store/);
  });

  test(name + ' 独立核对 companion 顶层字段和十六张图，兼容层也须先验图再拒绝非原生存储', t => {
    const { dir, check } = fixture(t, mac);
    assert.throws(() => check({ companion: undefined, nested: { companion } }), /companion object/);
    assert.throws(() => check({ companion: companions }), /companion\.api/);
    for (const key of Object.keys(companion)) {
      assert.throws(() => check({ companion: { ...companion, [key]: false } }), new RegExp('companion\\.' + key));
    }
    assert.equal(cuePngs.size, 16);
    for (const [file, data] of cuePngs) {
      const path = join(dir, 'companion', file);
      unlinkSync(path);
      assert.throws(() => check({ native_store: false }), new RegExp(file));
      writeFileSync(path, data);
    }
    assert.throws(() => check({ native_store: false }), /native_store/);
  });

  test(name + ' 主报告须精确记录 play 版本、事件数、两档大小、两个包和十一项实测', t => {
    const { check } = fixture(t, mac);
    for (const invalid of [undefined, null, false, true, 1, 'true', []]) {
      assert.throws(() => check({ play: invalid }), /play object/);
    }
    assert.throws(() => check({ play: undefined, nested: { play } }), /play object/);
    assert.throws(() => check({ play: { ...play, extra: true } }), /unexpected play data/);
    for (const [key, value] of Object.entries(play)) {
      const invalid = Array.isArray(value) ?
        [{ ...value }, value.join(','), value.toReversed(), value.slice(1), [...value, value[0]],
          value.with(1, value[0]), value.map(v => typeof v === 'string' ? v.toUpperCase() : String(v))] :
        value === true ? [false, 0, 1, 'true', [], {}] : [0, true, 73, 88, value + 1, String(value)];
      for (const wrong of [undefined, null, ...invalid]) {
        assert.throws(() => check({ play: { ...play, [key]: wrong } }), new RegExp('play\\.' + key));
      }
    }
  });

  test(name + ' 主报告保留八个实际过渡格，拒绝旧 32、43 段和缺失复用格', t => {
    const { check } = fixture(t, mac);
    const key = mac ? 'atlas_frames' : 'tiles';
    for (const actions of mac ? [range(1, 33), range(1, 44), range(1, 71), range(1, 81), range(1, 85), range(1, 87).with(31, 33),
      range(1, 87).with(69, 69), range(1, 87).with(79, 79), range(1, 87).with(83, 83), range(1, 87).with(85, 85)] :
      [32, 43, 44, 70, 80, 84, 85, '70', '80', '84', '86']) {
      assert.throws(() => check({ actions }), /actions/);
    }
    for (const bad of [207, 218, 220, 226, 228, 232, '228', 254, 255, 256, 257, '255', '257', '258']) assert.throws(() => check({ [key]: bad }), new RegExp(key));
    for (const bad of [209, 220, 225, 226, 231, 232, '226', 252, 253, 254, 255, '253', '255', '256']) assert.throws(() => check({ physical_tiles: bad }), /physical_tiles/);
    for (const bad of [range(207, 213), range(207, 226), range(207, 215).toReversed()]) {
      assert.throws(() => check({ transition_seen: bad }), /transition_seen/);
    }
  });

  test(name + ' 逐张解码鼓面，拦截缺图、坏图、透明、空白、挪用和几乎重复的实绘', t => {
    const { dir, check, playFile } = fixture(t, mac);
    const verify = () => checkPlayImages(join(dir, 'play'));
    const blank = surface(288, 144), transparent = encode(blank);
    blank.data.fill(255);
    const flat = encode(blank);
    for (const [i, name] of playNames.entries()) {
      const file = playFile(name), pattern = new RegExp(name + '\\.png');
      rmSync(file);
      assert.throws(() => check({ native_store: false }), pattern);
      mkdirSync(file);
      assert.throws(verify, /missing regular play image/);
      rmSync(file, { recursive: true });
      const broken = Buffer.from(playPngs[i]);
      broken[broken.length - 1] ^= 1;
      for (const data of [Buffer.alloc(0), broken, playPngs[i].subarray(0, 33), transparent, flat]) {
        writeFileSync(file, data);
        assert.throws(verify, pattern);
      }
      for (let j = 0; j < i; ++j) {
        writeFileSync(file, playPngs[j]);
        assert.throws(verify, new RegExp(name + '\\.png too similar to ' + playNames[j]));
      }
      writeFileSync(file, playPngs[i]);
    }
    const copy = playImage(0, 576, 288);
    for (let i = 0; i < copy.data.length; i += 4) {
      if (!copy.data[i + 3]) copy.data.writeUInt32BE(0x12345600, i);
    }
    copy.data.writeUInt32BE(0x000000ff, 4 * (120 * copy.width + 144));
    writeFileSync(playFile('star-replay'), encode(copy, { filtered: true }));
    assert.throws(check, /star-replay\.png too similar to star-input/);
  });

  test(name + ' 正式领养须在顶层报告单伙伴模式与十二项布尔真值，拒绝缺项和额外资料', t => {
    const { check } = fixture(t, mac);
    for (const invalid of [undefined, null, false, true, 3, 'true', []]) {
      assert.throws(() => check({ adoption: invalid }), /adoption object/);
    }
    assert.throws(() => check({ adoption: undefined, single: { adoption } }), /adoption object/);
    assert.throws(() => check({ adoption: {} }), /adoption\.mode/);
    for (const [key, value] of Object.entries(adoption)) {
      if (key === 'packs') continue;
      const invalid = value === true ? [false, 0, 1, 'true', [], {}] : [true, 1, 2, 3.1, 4, '3'];
      for (const wrong of [undefined, null, ...invalid]) {
        assert.throws(() => check({ adoption: { ...adoption, [key]: wrong } }), new RegExp('adoption\\.' + key));
      }
    }
    assert.throws(() => check({ adoption: { ...adoption, instance_id: 'synthetic' } }), /unexpected adoption data/);
  });

  test(name + ' 正式领养仅接受星月、晴芽两个有序包编号，拒绝重复、调换与冒名', t => {
    const { check } = fixture(t, mac);
    const ids = adoption.packs;
    const reject = packs => assert.throws(() => check({ adoption: { ...adoption, packs } }), /adoption\.packs/);
    for (const wrong of [undefined, null, true, ids.join(','), { ...ids }, [], ids.slice(1),
      ids.toReversed(), [...ids, ids[0]]]) reject(wrong);
    const gridId = read('assets/tests/fixtures/grid-a.json').packId;
    for (const [i, id] of ids.entries()) {
      for (const wrong of [null, 1, [id], ids[1 - i], id.toUpperCase(), gridId, 'fake']) reject(ids.with(i, wrong));
    }
  });

  test(name + ' 初遇四图逐张解码，拒绝缺失、损坏、过小、透明、纯色和多余图片', t => {
    const { check, dir, adoptionFile, png } = fixture(t, mac);
    const verify = () => checkAdoptionImages(join(dir, 'adoption'));
    for (const [key, original] of Object.entries(adoptionPngs)) {
      const file = adoptionFile(key), pattern = new RegExp(key + '\\.png');
      rmSync(file);
      assert.throws(check, pattern);
      mkdirSync(file);
      assert.throws(verify, /missing regular adoption image/);
      rmSync(file, { recursive: true });
      const blank = surface(key === 'compact' ? 288 : 384, 384), transparent = encode(blank);
      blank.data.fill(255);
      const damaged = Buffer.from(original);
      damaged[damaged.length - 1] ^= 1;
      for (const [bytes, reason] of [[Buffer.alloc(0), 'signature'], [damaged, 'CRC'], [png, 'dimensions'],
        [transparent, 'missing visible window'], [encode(blank), 'flat window interior']]) {
        writeFileSync(file, bytes);
        assert.throws(verify, new RegExp(key + '\\.png.*' + reason));
      }
      writeFileSync(file, original);
    }
    writeFileSync(adoptionFile('dark'), adoptionPngs.welcome);
    assert.throws(() => check({ native_store: false }), /unexpected adoption images/);
  });

  test(name + ' 初遇常规三态尺寸一致、画面两两不同，窄窗不能复用常规图', t => {
    const { check, adoptionFile } = fixture(t, mac);
    writeFileSync(adoptionFile('starmoon'), adoptionPngs.welcome);
    writeFileSync(adoptionFile('qingya'), adoptionPngs.welcome);
    assert.throws(check, /starmoon\.png too similar to welcome\.png/);
    writeFileSync(adoptionFile('starmoon'), adoptionPngs.starmoon);
    writeFileSync(adoptionFile('qingya'), adoptionPngs.qingya);
    for (const [key, source] of [['starmoon', 'welcome'], ['qingya', 'welcome'], ['qingya', 'starmoon']]) {
      writeFileSync(adoptionFile(key), adoptionPngs[source]);
      assert.throws(check, new RegExp(key + '\\.png too similar to ' + source + '\\.png'));
      writeFileSync(adoptionFile(key), adoptionPngs[key]);
    }
    const copy = adoptionImage(null);
    for (let i = 0; i < copy.data.length; i += 4) {
      if (!copy.data[i + 3]) copy.data.writeUInt32BE(0xffffff00, i);
    }
    for (let y = 96; y < 112; y++) {
      copy.data.fill(255, 4 * (y * copy.width + 96), 4 * (y * copy.width + 112));
    }
    writeFileSync(adoptionFile('starmoon'), encode(copy, { filtered: true }));
    assert.throws(check, /starmoon\.png too similar to welcome\.png/);
    writeFileSync(adoptionFile('starmoon'), adoptionPngs.starmoon);
    for (const [width, height] of [[383, 384], [384, 383]]) {
      writeFileSync(adoptionFile('qingya'), encode(adoptionImage('qingya', width, height)));
      assert.throws(check, /qingya\.png.*dimensions/);
    }
    writeFileSync(adoptionFile('qingya'), adoptionPngs.qingya);
    for (const bytes of [adoptionPngs.qingya, encode(adoptionImage('qingya', 320, 320))]) {
      writeFileSync(adoptionFile('compact'), bytes);
      assert.throws(check, /compact\.png.*narrow/);
    }
  });

  test(name + ' 双伙伴每一项都须实测，拒绝缺项、旧版、串档、私有内容和类型冒充', t => {
    const { check } = fixture(t, mac);
    for (const invalid of [undefined, null, 1, true, 'true', []]) {
      assert.throws(() => check({ companions: invalid }), /companions object/);
    }
    for (const [key, value] of Object.entries(companions)) {
      const invalid = value === true ? [false, 0, 1] : [value - 1, value + 1, true];
      for (const wrong of [undefined, null, String(value), ...invalid]) {
        assert.throws(() => check({ companions: { ...companions, [key]: wrong } }), new RegExp('companions\\.' + key));
      }
    }
    assert.throws(() => check({ companions: { ...companions, instance_id: 'synthetic' } }), /companions data/);
    assert.throws(() => check({ actions: mac ? range(1, 27) : 26 }), /actions/);
    assert.throws(() => check({ actions: mac ? range(1, 87).with(19, 21) : '80' }), /actions/);
  });

  test(name + ' 身份、再领养、心形、闪星分别实绘，不可缺失、损坏、留白或重复', t => {
    const { check, companionFile } = fixture(t, mac);
    for (const [i, key] of companionImages.entries()) {
      const file = companionFile(key), pattern = new RegExp(key.split('/').at(-1) + '\\.png');
      rmSync(file);
      assert.throws(check, pattern);
      for (const png of [Buffer.alloc(0), encode(surface(128, 96)), bubblePngs[i ^ 1]]) {
        writeFileSync(file, png);
        assert.throws(check, pattern);
      }
      writeFileSync(file, bubblePngs[i]);
    }
  });

  test(name + ' 系统 SQLite 证据最后校验，兼容层、旧升级标记和非布尔值均不能代替', t => {
    const { check, proactiveFile } = fixture(t, mac);
    for (const value of [undefined, false, null, 0, 1, 'true', [], {}]) {
      assert.throws(() => check({ native_store: value }), /native_store/);
    }
    assert.throws(() => check({ upgraded: true }), /retired evidence upgraded/);
    assert.throws(() => check({ native_store: false, wine: true }), /native_store/);
    rmSync(proactiveFile('lines/B36'));
    assert.throws(() => check({ native_store: false, wine: true }), /B36\.png/);
  });

  test(name + ' 主动交流须实测开关、非抢焦、独立示例、撤权、停表与正负空闲取样', t => {
    const { check } = fixture(t, mac);
    check({ proactive: { ...proactive, idle_reads: 1 } });
    for (const invalid of [undefined, false, 1, 'true', null, []]) {
      assert.throws(() => check({ proactive: invalid }), /proactive object/);
    }
    for (const [key, value] of Object.entries(proactive)) {
      if (Array.isArray(value)) continue;
      const invalid = typeof value === 'boolean' ? [false, 0, 1, 'true'] :
        [-1, value + 0.5, String(value), true, key === 'idle_reads' ? 0 : value + 1, 2 ** 53];
      for (const wrong of [undefined, null, ...invalid]) {
        assert.throws(() => check({ proactive: { ...proactive, [key]: wrong } }), new RegExp('proactive\\.' + key));
      }
    }
  });

  test(name + ' 主动计时、两次未回应夹普通句和重开后恢复的顺序、类型、边界必须精确', t => {
    const { check } = fixture(t, mac);
    for (const key of ['durations_ms', 'unanswered', 'intervals_ms']) {
      const values = proactive[key];
      const reject = wrong => assert.throws(
        () => check({ proactive: { ...proactive, [key]: wrong } }), new RegExp('proactive\\.' + key));
      for (const wrong of [undefined, null, values.join(','), values.slice(1), [...values, 0],
        [...values.slice(1), values[0]]]) reject(wrong);
      for (const [i, value] of values.entries()) {
        for (const wrong of [null, true, String(value), -1, value - 1, value + 1]) reject(values.with(i, wrong));
      }
    }
  });

  test(name + ' 主动六款、真实短答、设置示例和逐句 36 + 16 张缺一不可，错号也不行', t => {
    const { check, proactiveFile } = fixture(t, mac);
    assert.equal(proactivePngs.size, 60);
    for (const [key, png] of proactivePngs) {
      const file = proactiveFile(key);
      rmSync(file);
      assert.throws(check, new RegExp(key.split('/').at(-1) + '\\.png'));
      writeFileSync(file, png);
    }
    writeFileSync(proactiveFile('lines/B36-yes'), proactivePngs.get('accept'));
    assert.throws(check, /unexpected line images.*B36-yes\.png/);
  });

  test(name + ' 主动证据逐张解码，拒绝破损、过小、畸形、透明、纯色及不透明边角', t => {
    const { check, proactiveFile, png } = fixture(t, mac);
    const damaged = Buffer.from(proactivePngs.get('accept'));
    damaged[damaged.length - 1] ^= 1;
    const opaque = surface(128, 96);
    opaque.data.fill(255);
    const corner = proactiveImage(7);
    corner.data.writeUInt32BE(0xffffffff, corner.data.length - 4);
    const invalid = [damaged, Buffer.alloc(0), png, encode(surface(96, 160)), encode(surface(128, 96)),
      encode(opaque), encode(bubbleImage(0, 1, 0x181326ff)), encode(corner)];
    for (const key of ['accept', 'preview', 'lines/B01', 'lines/B07-yes']) {
      for (const bytes of invalid) {
        writeFileSync(proactiveFile(key), bytes);
        assert.throws(check, new RegExp(key.split('/').at(-1) + '\\.png'));
      }
      writeFileSync(proactiveFile(key), proactivePngs.get(key));
    }
  });

  test(name + ' 拒绝用旧图、缩放或局部改色替换主动图，代表图只可重用相应主句或短答', t => {
    const { check, proactiveFile, geometry } = fixture(t, mac);
    const almost = proactiveImage(7, 43);
    almost.data.writeUInt32BE(0xff0088ff, 4 * (42 * almost.width + 46));
    const padding = proactiveImage(3);
    for (let i = 0; i < padding.data.length; i += 4) {
      if (!padding.data[i + 3]) padding.data.writeUInt32BE(0xffffff00, i);
    }
    for (const [key, source] of [
      ['cloud', 'ears'], ['accept', 'preview'], ['preview', 'lines/B24'], ['accept', 'lines/B01'],
      ['ears', 'lines/B10'], ['note', 'lines/B21-yes'], ['night', 'lines/B02'],
      ['night', 'lines/B01'], ['note', 'lines/B24'], ['burst', 'lines/B06'], ['cloud', 'lines/B02'],
      ['lines/B04', 'lines/B01'], ['lines/B07-yes', 'lines/B07'], ['lines/B35-yes', 'lines/B25-yes'],
      ['preview', bubblePngs[3]], ['lines/B24', linePngs[9]],
      ['lines/B08-yes', encode(almost, { filtered: true })],
      ['preview', encode(padding)],
    ]) {
      writeFileSync(proactiveFile(key), typeof source === 'string' ? proactivePngs.get(source) : source);
      assert.throws(check, /too similar/);
      writeFileSync(proactiveFile(key), proactivePngs.get(key));
    }
    // Include matching control coordinates so a scaled copy reaches the pixel check.
    const enlarged = { width: 128, height: 96, close: [60, 34, 10, 16], accept: [24, 34, 26, 16], later: [74, 34, 26, 16] };
    writeFileSync(proactiveFile('lines/B11'), encode(proactiveImage(8, 8, 2)));
    writeFileSync(geometry, JSON.stringify({ scale: 2, lines: { ...layouts, B11: enlarged } }));
    assert.throws(check, /too similar/);
    writeFileSync(proactiveFile('lines/B11'), proactivePngs.get('lines/B11'));
    writeFileSync(geometry, JSON.stringify({ scale: 2, lines: layouts }));
    writeFileSync(proactiveFile('accept'), proactivePngs.get('lines/B35-yes'));
    check();
    writeFileSync(proactiveFile('cloud'), encode(proactiveImage(3, 106)));
    assert.throws(check, /cloud\.png must show B03/);
  });

  test(name + ' 控件测量必须完整并与实图一致，邀请恰有两个可见选项，短答只保留关闭键', t => {
    const { check, dir, geometry: file } = fixture(t, mac);
    rmSync(file);
    assert.throws(check, /(?:layout|geometry)\.json/);
    const verify = (changes, scale = 2) => {
      writeFileSync(file, JSON.stringify({ scale, lines: { ...layouts, ...changes } }));
      check();
    };
    verify();
    checkProactiveImages(join(dir, 'proactive'), mac);
    assert.throws(() => verify({}, '2'), /scale/);
    assert.throws(() => verify({ B36: undefined }), /json lines/);
    assert.throws(() => verify({ B01: { ...single, width: '64' } }), /B01\.png layout width/);
    assert.throws(() => verify({ B07: single }), /B07\.png layout accept/);
    assert.throws(() => verify({ 'B07-yes': ask }), /B07-yes\.png layout accept/);
    for (const close of [null, [1, 2], [-1, 20, 4, 4], [0, 0, 2, 2], [25, 11, 3, 2], ask.later]) {
      assert.throws(() => verify({ B07: { ...ask, close } }), /B07\.png layout/);
    }
    assert.throws(() => verify({ B07: { ...ask, accept: ask.later, later: ask.accept } }), /accept left of later/);
  });

  test(name + ' 气泡实报须按顺序匹配欢迎语和十二句回复，布局结果须为布尔真值', t => {
    const { check } = fixture(t, mac);
    check({ bubbles: { ...bubbles, theme_fonts: ['example'], extra: true } });
    for (const invalid of [undefined, null, 1, []]) {
      assert.throws(() => check({ bubbles: invalid }), /bubbles object/);
    }
    for (const [key, values] of Object.entries({
      welcome: [true, '1', 0, 2], replies: [bubbles.replies.flat(), bubbles.replies.slice(1), bubbles.replies.toReversed()],
      buttons_stable: [false, 1, 'true'], long_text_fits: [false, 1, 'true'],
    })) {
      for (const value of [undefined, ...values]) {
        assert.throws(() => check({ bubbles: { ...bubbles, [key]: value } }), new RegExp('bubbles\\.' + key));
      }
    }
    for (const [group, row] of bubbles.replies.entries()) {
      for (const [i, id] of row.entries()) {
        for (const wrong of [String(id), id % 6 + 1]) {
          const replies = bubbles.replies.with(group, row.with(i, wrong));
          assert.throws(() => check({ bubbles: { ...bubbles, replies } }), /bubbles\.replies/);
        }
      }
    }
  });

  test(name + ' 六张气泡预览缺一不可，拒绝破损、透明、纯色和过小的图片', t => {
    const { check, bubbleFile, png } = fixture(t, mac);
    for (const [i, style] of styles.entries()) {
      rmSync(bubbleFile(style));
      assert.throws(check, new RegExp(style + '\\.png'));
      writeFileSync(bubbleFile(style), bubblePngs[i]);
    }
    const damaged = Buffer.from(bubblePngs[0]);
    damaged[damaged.length - 1] ^= 1;
    const blank = surface(128, 96);
    const transparent = encode(blank);
    blank.data.fill(255);
    const opaque = encode(blank);
    const flat = encode(bubbleImage(0, 1, 0x181326ff));
    for (const image of [damaged, Buffer.alloc(0), transparent, opaque, flat, png]) {
      writeFileSync(bubbleFile('cloud'), image);
      assert.throws(check, /cloud\.png/);
    }
  });

  test(name + ' 逐对拒绝重复气泡，缩放、改色或只改几个像素也不能通过', t => {
    const { check, bubbleFile } = fixture(t, mac);
    for (const [i, style] of styles.entries()) {
      for (let j = 0; j < i; j++) {
        writeFileSync(bubbleFile(style), bubblePngs[j]);
        assert.throws(check, new RegExp(style + '\\.png too similar to ' + styles[j] + '\\.png'));
      }
      writeFileSync(bubbleFile(style), bubblePngs[i]);
    }
    const copy = bubbleImage(0, 2);
    copy.data.writeUInt32BE(0xff0000ff, 0);
    const padded = bubbleImage(0);
    for (let i = 0; i < padded.data.length; i += 4) {
      if (!padded.data[i + 3]) padded.data.writeUInt32BE(0xffffff00, i);
    }
    for (const image of [copy, padded, bubbleImage(0, 1, colors[1])]) {
      writeFileSync(bubbleFile('ears'), encode(image, { filtered: true }));
      assert.throws(check, /ears\.png too similar to cloud\.png/);
    }
    writeFileSync(bubbleFile('ears'), encode(bubbleImage(1, 2)));
    check();
  });

  test(name + ' 十三张逐句图须齐全、非空且等宽等高', t => {
    const { check, lineFile } = fixture(t, mac);
    for (const [i, line] of lineNames.entries()) {
      rmSync(lineFile(line));
      assert.throws(check, new RegExp(line + '\\.png'));
      writeFileSync(lineFile(line), linePngs[i]);
    }
    const file = lineFile('joke-4');
    const blank = surface(128, 96);
    const transparent = encode(blank);
    blank.data.fill(255);
    for (const image of [Buffer.alloc(0), linePngs[12].subarray(0, -1), transparent, encode(blank)]) {
      writeFileSync(file, image);
      assert.throws(check, /joke-4\.png/);
    }
    for (const [width, height] of [[129, 96], [128, 97]]) {
      const resized = surface(width, height);
      lineImage(12).data.copy(resized.data);
      writeFileSync(file, encode(resized));
      assert.throws(check, /joke-4\.png: inconsistent line dimensions/);
    }
  });

  test(name + ' 逐句图允许同款轮廓，逐对拒绝重复内容和微小改动', t => {
    const { check, lineFile } = fixture(t, mac);
    for (const [i, line] of lineNames.entries()) {
      for (let j = 0; j < i; j++) {
        writeFileSync(lineFile(line), linePngs[j]);
        assert.throws(check, new RegExp(line + '\\.png too similar to ' + lineNames[j] + '\\.png'));
      }
      writeFileSync(lineFile(line), linePngs[i]);
    }
    const copy = lineImage(0);
    copy.data.writeUInt32BE(0xff0000ff, 4 * (42 * copy.width + 46));
    writeFileSync(lineFile('greet-1'), encode(copy, { filtered: true }));
    assert.throws(check, /greet-1\.png too similar to welcome\.png/);
  });

  test(name + ' 标准报告要求完整的 life，允许附加字段和边界内的横移误差', t => {
    const { check } = fixture(t, mac);
    const { life } = mac ? macReport : winReport;
    for (const dx of [-1e-6, 1e-6]) check({ life: { ...life, reunion_dx: dx, extra: true } });
    for (const value of [undefined, null, [], 1]) assert.throws(() => check({ life: value }), /life object/);
    const wrong = {
      api: 2, bytes: 47, days: [1, 90, 91, 365, 366, 365], phases: [1, 1, 1, 2, 3, 3],
      reunion_count: 2, reunion_dx: 1.01e-6, silent_next_ms: 1, hidden_reunion_count: 1,
    };
    for (const [key, value] of Object.entries(commonLife)) {
      const wrongType = Array.isArray(value) ? value.map(String) : value === true ? 1 : String(value);
      for (const invalid of [undefined, wrong[key] ?? false, wrongType]) {
        assert.throws(() => check({ life: { ...life, [key]: invalid } }), new RegExp('life\\.' + key));
      }
    }
    for (const dx of [null, -1.01e-6]) {
      assert.throws(() => check({ life: { ...life, reunion_dx: dx } }), /life\.reunion_dx/);
    }
    assert.throws(() => check({ pointer_delay_ms: 1 }), /pointer_delay_ms/);
    assert.throws(() => check({ mouse_samples: 0 }), /retired evidence/);
  });

  test(name + ' 必须在报告旁提供可解码、有内容的 life.png', t => {
    const { check, dir, png } = fixture(t, mac);
    const file = join(dir, 'life.png');
    const damaged = Buffer.from(png);
    damaged[damaged.length - 1] ^= 1;
    writeFileSync(file, damaged);
    assert.throws(check, /life\.png.*CRC/);
    writeFileSync(file, encode(surface(2, 2)));
    assert.throws(check, /life\.png/);
    rmSync(file);
    writeFileSync(join(dir, 'other.png'), png);
    assert.throws(check, /life\.png/);
  });
}

test('macOS 双角色动作总览最长边限 4096 像素，保留解码器超预算反例', t => {
  const { check, dir } = fixture(t, true);
  for (const name of ['actions.png', 'actions-qingya.png']) {
    const file = join(dir, name);
    const original = readFileSync(file);
    unlinkSync(file);
    assert.throws(check, new RegExp(name));
    for (const [w, h] of [[4096, 2], [2, 4096], [4097, 2], [2, 4097], [8192, 2], [8193, 2], [10148, 2]]) {
      const sheet = surface(w, h);
      sheet.data.writeUInt32BE(0xff8844ff, 4);
      writeFileSync(file, encode(sheet));
      if (Math.max(w, h) <= 4096) check();
      else assert.throws(check, new RegExp(name + (w > 8192 ? '.*PNG dimensions outside budget' : '.*4096')));
    }
    writeFileSync(file, original);
  }
});

test('macOS 逐项验证 18 种解锁情形，严格区分布尔值、数字和字符串', t => {
  const { check } = fixture(t, true);
  const scenarios = macReport.life.unlock_reunions;
  const reject = results => assert.throws(
    () => check({ life: { ...macReport.life, unlock_reunions: results } }), /life\.unlock_reunions/);
  for (const invalid of [undefined, null, [], { ...scenarios, unknown: false }]) reject(invalid);
  for (const [name, expected] of Object.entries(scenarios)) {
    for (const invalid of [undefined, !expected, Number(expected), String(expected)]) {
      reject({ ...scenarios, [name]: invalid });
    }
  }
});

test('macOS 重逢输入和息屏结果须与自测顺序一致，不能漏项、重复或替换', t => {
  const { check } = fixture(t, true);
  check({ life: { ...macReport.life, reunion_clip: 'reunion.calm' } });
  for (const reunion_clip of [undefined, '', 'idle.yawn', 'h.flutter', 'chain.pair']) {
    assert.throws(() => check({ life: { ...macReport.life, reunion_clip } }), /life\.reunion_clip/);
  }
  for (const key of ['reunion_input', 'display_sleep_reunions']) {
    const expected = macReport.life[key];
    const reject = values => assert.throws(
      () => check({ life: { ...macReport.life, [key]: values } }), new RegExp('life\\.' + key));
    for (const invalid of [undefined, expected.slice(1), [...expected, expected[0]], expected.toReversed()]) {
      reject(invalid);
    }
    for (const [i, value] of expected.entries()) {
      if (typeof value === 'boolean') {
        reject(expected.with(i, !value));
        reject(expected.with(i, Number(value)));
      } else {
        reject(expected.with(i, expected[(i + 1) % expected.length]));
      }
    }
  }
});

test('Windows 必须实测一次解锁重逢、掠过不打断、停留接管及前台恢复', t => {
  const { check } = fixture(t, false);
  for (const [key, invalid] of Object.entries({
    locked_reunion_count: [0, 2, true, '1'], sweep_kept_reunion: [false, 1, 'true'],
    hover_interrupted: [false, 1, 'true'], foreground_resumed: [false, 1, 'true'],
  })) {
    for (const value of [undefined, ...invalid]) {
      assert.throws(() => check({ life: { ...winReport.life, [key]: value } }), new RegExp('life\\.' + key));
    }
  }
});

test('Windows 不接受旧 ABI、降级的演出计数或不匹配的面板和图片数', t => {
  const { check, dir, png } = fixture(t, false);
  for (const [key, invalid] of Object.entries({
    abi: [undefined, 1, true, '2'], autonomousShows: [14, 15.5, '15'], panels: [4, 6], pngs: [32, 34],
  })) {
    for (const value of invalid) assert.throws(() => check({ [key]: value }), new RegExp(key));
  }
  writeFileSync(join(dir, 'extra.png'), png);
  assert.throws(check, /root PNG count/);
  assert.throws(() => check({ native_store: false }), /root PNG count/);
});

test('Windows 主报告两种文件名必须同时存在且逐字节一致', t => {
  const { dir } = fixture(t, false);
  const report = join(dir, 'report.json'), results = join(dir, 'results.json');
  checkDefault(results, false);
  writeFileSync(results, JSON.stringify({ ...winReport, play: { ...play, echo: false } }));
  for (const file of [report, results]) assert.throws(() => checkDefault(file, false), /must match/);
  rmSync(results);
  assert.throws(() => checkDefault(report, false), /results\.json/);
});
