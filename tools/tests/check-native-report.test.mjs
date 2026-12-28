// Synthetic evidence only. Never read or patch the reports produced by a native run.
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { encode, surface } from '../../assets/tools/png.mjs';
import { checkDefault } from '../check-native-report.mjs';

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
const common = {
  physical_tiles: 209, transition_tiles: 8, transition_seen: range(207, 215),
  pointer_delay_ms: 0, hover_gate_ms: 200, glide_tail_pt: [35.72233, 35.72233, 38.62977, 38.62977],
  glide_last_quarter: [0.13474, 0.13474, 0.13183, 0.13183],
};
const macReport = {
  ...common, result: 'passed', profile_reopens: 3, visible_windows_at_exit: 0,
  life: {
    ...commonLife,
    unlock_reunions: {
      darkUnlock: false, deadline: true, fullscreen: false, fullscreenOnUnlock: false, hidden: false,
      hideAfterWake: false, late: false, lockOnly: false, longLock: false, noDisplay: false, paused: false,
      reduced: false, rollback: false, shortSleep: false, sleepAgain: false, unlockFirst: true,
      wakeFirst: true, writeFailure: false,
    },
    reunion_input: ['baseline', 'pending', 'crossing', 'playing', 'dwell', 'pressPending', 'pressPlaying'],
    display_sleep_reunions: [false, false, true],
  },
  sizes_pt: [96, 104], render_scales: [1, 2], actions: [...range(1, 20), ...range(21, 27)],
  atlas_frames: 207, live_tiles: [...range(4, 8), ...range(95, 135)], performance_tiles: range(135, 207),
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
  ...common, passed: true, abi: 1, hidden: true, upgraded: true, reopens: 3, actions: 25,
  life: {
    ...commonLife, locked_reunion_count: 1, sweep_kept_reunion: true, hover_interrupted: true, foreground_resumed: true,
  },
  tiles: 207, swatTiles: 4, performanceTiles: 72, replies: 12, panels: 5, clockTestMs: 360000, pngs: 33,
  zoneTouches: 24, transitionTouches: 4, windowLosses: 3, floorSamples: 0, spreadMs: 320, tossMs: 886,
  autonomousShows: 15, firstFloorActivityMs: 3000, flightSamples: 1, flightTicks: 4, glideSpeed: 176,
  throws: speeds.map((speed, i) => ({ speed, travel: travel[i], rise: rise[i], duration: duration[i] })),
  arcApex: [524.05356, 542.08], arcLanding: [670.97453, 624],
};
const macImages = `
  actions adoption adoption-dark edge.climb edge.hang edge.peek-left edge.peek-right h.flutter h.pounce
  h.sneeze h.starplay help help-compact idle.front idle.loaf idle.look idle.rest idle.wash idle.yawn
  interaction interaction-dark interaction-reply interaction-with-pet life live-actions performances pet pet-pat
  play.roll rename run.edge swat touch.highfive touch.hover touch.swat transitions window-follow window-glide
  window-landing window-occluded window-run window-walk`;
const winImages = `
  adoption pet pat chat life glide wall-catch rename help pet-150 look starplay rest peek-left peek-right
  climb hang front loaf hover run pounce swat highfive wash yawn roll flutter sneeze window-landing
  window-moved window-occluded transitions`;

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
  const check = (changes = {}) => {
    writeFileSync(file, JSON.stringify({ ...(mac ? macReport : winReport), ...changes }));
    checkDefault(file, mac);
  };
  check();
  return { check, dir, png };
}

test('星月与根包、锁文件均为 0.7.0', () => {
  const read = file => JSON.parse(readFileSync(file, 'utf8'));
  const lock = read('package-lock.json');
  for (const item of [read('assets/starmoon/manifest.json'), read('package.json'), lock, lock.packages['']]) {
    assert.equal(item.version, '0.7.0');
  }
});

for (const [name, mac] of [['macOS', true], ['Windows', false]]) {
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

test('Windows 不接受缺少升级证据、降级的演出计数或不匹配的面板和图片数', t => {
  const { check, dir, png } = fixture(t, false);
  for (const [key, invalid] of Object.entries({
    upgraded: [undefined, false, 1, 'true'], autonomousShows: [14, 15.5, '15'], panels: [4, 6], pngs: [32, 34],
  })) {
    for (const value of invalid) assert.throws(() => check({ [key]: value }), new RegExp(key));
  }
  writeFileSync(join(dir, 'extra.png'), png);
  assert.throws(check, /root PNG count/);
});
