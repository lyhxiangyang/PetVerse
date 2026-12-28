// Synthetic evidence only. Never read or patch the reports produced by a native run.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { encode, surface } from '../../assets/tools/png.mjs';
import { checkDefault, checkGrid } from '../check-native-report.mjs';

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
const common = {
  bubbles, physical_tiles: 209, transition_tiles: 8, transition_seen: range(207, 215),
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
  mkdirSync(join(dir, 'bubbles', 'lines'), { recursive: true });
  const bubbleFile = name => join(dir, 'bubbles', name + '.png');
  styles.forEach((name, i) => writeFileSync(bubbleFile(name), bubblePngs[i]));
  const lineFile = name => join(dir, 'bubbles', 'lines', name + '.png');
  lineNames.forEach((name, i) => writeFileSync(lineFile(name), linePngs[i]));
  const check = (changes = {}) => {
    writeFileSync(file, JSON.stringify({ ...(mac ? macReport : winReport), ...changes }));
    checkDefault(file, mac);
  };
  check();
  return { check, dir, png, bubbleFile, lineFile };
}

test('星月与根包、锁文件均为 0.7.0', () => {
  const read = file => JSON.parse(readFileSync(file, 'utf8'));
  const lock = read('package-lock.json');
  for (const item of [read('assets/starmoon/manifest.json'), read('package.json'), lock, lock.packages['']]) {
    assert.equal(item.version, '0.7.0');
  }
});

for (const stage of ['a', 'b']) {
  test(`旧网格 ${stage} 的欢迎语和首句问候都应回退到奶油云`, t => {
    const dir = mkdtempSync(join(tmpdir(), 'petverse-grid-'));
    t.after(() => rmSync(dir, { recursive: true, force: true }));
    const expanded = stage === 'b';
    const clip = expanded ? 'flash' : 'blink';
    const tiles = expanded ? [6, 6, 6, 6, 1, 1, 1, 1, 8, 8, 6, 6, 6, 6, 0] :
      [4, 4, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 0, 0, 0];
    const report = {
      passed: true, id: 'test.grid', default_name: '校验', cell: 128, columns: 3, rows: expanded ? 3 : 2,
      baseline: 112, menu: expanded ? ['闪烁', '变色'] : ['闪烁'], welcome_bubble: 1, greet_bubble: 1,
      samples_ms: [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400],
      menu_clip: clip, face_clip: clip, zone_clip: expanded ? clip : 'tap', end_clip: 'sit',
      hold_tile: expanded ? 7 : 0, alpha_hit: true, corner_passthrough: true, ledge_error_pt: 0,
      menu_tiles: tiles, face_tiles: tiles, reduced_tiles: [...Array(14).fill(expanded ? 8 : 5), 0],
      zone_tiles: expanded ? tiles : [3, 3, 3, 3, 3, 2, 2, 2, 2, 3, 3, 3, 3, 0, 0],
    };
    const image = surface(96, 96);
    for (let y = 12; y < 84; y++) {
      for (let x = 18; x < 78; x++) image.data.writeUInt32BE(expanded ? 0x638feeff : 0xff7751ff, 4 * (96 * y + x));
    }
    for (const file of ['menu.png', 'face.png']) writeFileSync(join(dir, file), encode(image));
    const check = changes => {
      writeFileSync(join(dir, 'report.json'), JSON.stringify({ ...report, ...changes }));
      checkGrid(stage, false, dir);
    };
    check();
    for (const key of ['welcome_bubble', 'greet_bubble']) {
      for (const value of [undefined, 0, 2, '1', true]) {
        assert.throws(() => check({ [key]: value }), new RegExp(key));
      }
    }
  });
}

for (const [name, mac] of [['macOS', true], ['Windows', false]]) {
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
