// Synthetic reports and process results only. Never launch a desktop host.
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, join } from 'node:path';
import test from 'node:test';
import { checkStarReport, starCases, testStarExtension } from '../test-star-extension.mjs';

const read = path => JSON.parse(readFileSync(path, 'utf8'));
const star = read('assets/starmoon/manifest.json');
const framework = read('libs/pet-core/src/speech/zh-CN.json');
const samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];
const sneeze = [189, 189, 189, 189, 189, 191, 191, 191, 191, 192, 192, 192, 192, 193, 193];
const pat = [206, 18, 18, 18, 18, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21];
const wave = [134, 134, 134, 134, 134, 136, 136, 136, 137, 138, 138, 139, 139, 139, 139];
const menu = ['击掌', '洗脸', '伸懒腰', '打滚', '扇翅膀', '星星喷嚏'];
const common = {
  passed: true, id: star.packId, default_name: '星月', cell: 256, columns: 11, rows: 20, baseline: 250,
  welcome_text: framework.welcome, greet_reply: framework.replies.greet[0].text, welcome_bubble: 1, greet_bubble: 1,
  alpha_hit: true, corner_passthrough: true, samples_ms: samples, ledge_error_pt: 0,
  proactive_available: false, proactive_options: 0, proactive_wake: 0, examples_drawn: 1,
};
const reports = {
  original: {
    ...common, menu, menu_clip: 'h.sneeze', end_clip: 'h.sneeze', menu_tiles: sneeze,
    reduced_tiles: Array(15).fill(195), face_clip: 'h.sneeze', face_tiles: sneeze, zone_clip: 'touch.pat', zone_tiles: pat,
  },
  wave: {
    ...common, menu: [...menu, '挥挥爪'], menu_clip: 'h.wave', end_clip: 'h.wave', menu_tiles: wave,
    reduced_tiles: Array(15).fill(139), face_clip: 'h.sneeze', face_tiles: sneeze, zone_clip: 'h.wave', zone_tiles: wave,
  },
  minimal: {
    ...common, id: 'fdf438e6-f6fa-4b49-8fc1-3de0fed70e15', default_name: '单帧', menu: [], menu_tiles: [],
    menu_clip: '', reduced_tiles: [], hold_tile: 94,
  },
};

test('星月只追加片段、部位、事件绑定和表演，不更换身份、素材、话术或时钟', () => {
  const { valid } = starCases();
  assert.deepEqual(valid.original, star);
  assert.equal(star.schema, 5);
  assert.equal(star.version, '0.10.0');
  assert.equal(star.actions.length, 43);
  const extended = structuredClone(valid.wave);
  assert.equal(extended.actions.length, 44);
  const action = extended.actions.pop();
  assert.equal(action.id, 'h.wave');
  assert.equal(action.reduced, 140);
  assert.deepEqual(extended.manual.pop(), { name: '挥挥爪', clip: action.id });
  assert.deepEqual(extended.zones.front.pop(), { part: 'wave', rect: [0.29, 0.66, 0.35, 0.76] });
  assert.equal(extended.events['touch.part.wave'], action.id);
  delete extended.events['touch.part.wave'];
  assert.deepEqual(extended, star);
  assert.notEqual(valid.minimal.packId, star.packId);
  assert.deepEqual(valid.minimal.events, { 'pose.base': 'still' });
  assert.equal(valid.minimal.actions.length, 1);
  assert.deepEqual(valid.minimal.sha256, star.sha256);
});

test('三份回放均交实显欢迎与招呼，点区和菜单逐毫秒对照，单姿态仍能读示例', () => {
  for (const [stage, report] of Object.entries(reports)) {
    checkStarReport(stage, report);
    const reject = (key, wrong) => assert.throws(() => checkStarReport(stage, { ...report, [key]: wrong }),
      new RegExp(stage + ' ' + key));
    for (const key of Object.keys(report)) reject(key, undefined);
    for (const [key, wrong] of Object.entries({
      id: 'H.starmoon', welcome_text: '替换欢迎', greet_reply: '替换问候', welcome_bubble: 3, greet_bubble: 4,
      proactive_available: true, proactive_options: 1, proactive_wake: 1, examples_drawn: false,
      menu: stage === 'original' ? reports.wave.menu : menu, ledge_error_pt: '0',
    })) reject(key, wrong);
    for (const key of ['samples_ms', 'menu_tiles', 'face_tiles', 'zone_tiles', 'reduced_tiles']) {
      const values = report[key];
      if (!values) continue;
      reject(key, [...values, 0]);
      for (const i of values.keys()) reject(key, values.with(i, String(values[i])));
    }
  }
});

function fakeHost(t, intercept) {
  const dir = mkdtempSync(join(tmpdir(), 'petverse-synthetic-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  const exe = join(dir, 'stub');
  writeFileSync(exe, 'synthetic executable');
  writeFileSync(join(dir, 'pet_core.dll'), 'synthetic library');
  let scratch;
  try {
    testStarExtension(exe, (file, [mode, pack, out], options) => {
      assert.equal(file, exe);
      assert.equal(mode, '--self-test-pack');
      assert.equal(options.timeout, 90_000);
      assert.equal(options.windowsHide, true);
      assert.equal(options.env.PV_PACK_TRACE, '1');
      scratch ??= options.cwd;
      assert.equal(options.cwd, scratch);
      assert.equal(pack, join(scratch, 'starmoon'));
      const stage = basename(out);
      const m = read(join(pack, 'manifest.json'));
      const result = intercept({ stage, m, pack, out });
      if (result) return result;
      if (!reports[stage]) return { status: 1 };
      mkdirSync(out);
      writeFileSync(join(out, 'report.json'), JSON.stringify(reports[stage]));
      return { status: 0 };
    });
  } finally {
    assert.ok(scratch && !existsSync(scratch), 'cleaned temporary pack and output');
  }
}

test('每个负例只改动已通过的单姿态包或原包中的一项，并独立交给宿主拒绝', t => {
  const changes = {
    welcome: 'welcome', style: 'welcomeBubble', replies: 'replies', proactive: 'proactive',
    permissions: 'permissions', autonomy: 'autonomy', reward: 'actions', temperament: 'temperament',
    instance: 'instance_id', hash: 'sha256', schema4: 'schema',
  };
  const runs = [];
  let minimal;
  fakeHost(t, ({ stage, m, pack }) => {
    runs.push(stage);
    if (stage === 'original') assert.ok(readFileSync(join(pack, 'manifest.json'))
      .equals(readFileSync('assets/starmoon/manifest.json')));
    if (stage === 'minimal') minimal = m;
    if (stage in changes) {
      const key = changes[stage];
      assert.notDeepEqual(m[key], minimal[key]);
      assert.deepEqual(m, { ...minimal, [key]: m[key] });
    }
    if (stage === 'schema4') assert.equal(m.schema, 4);
    if (stage === 'partialEcho') {
      const expected = structuredClone(star);
      delete expected.events['echo.third'];
      assert.deepEqual(m, expected);
    }
    if (stage === 'shortSwing') {
      const swing = m.actions.find(a => a.id === 'drag.swing');
      assert.equal(swing.ms.reduce((a, b) => a + b), 299);
      swing.ms = [145, 75, 155, 85];
      assert.deepEqual(m, star);
    }
  });
  assert.deepEqual(runs, ['original', 'wave', 'minimal', ...Object.keys(changes), 'partialEcho', 'shortSwing']);
});

test('坏包必须明确拒绝，成功、崩溃、超时或仍产报告都不通过', t => {
  for (const invalid of ['schema4', 'partialEcho', 'shortSwing']) {
    assert.throws(() => fakeHost(t, ({ stage }) => stage === invalid && { status: 0 }),
      new RegExp(invalid + ' --self-test-pack'));
  }
  for (const result of [{ status: 0 }, { status: 2 }, { status: 1, signal: 'SIGABRT' },
    { status: 1, error: { code: 'ETIMEDOUT' } }]) {
    assert.throws(() => fakeHost(t, ({ stage }) => stage === 'welcome' && result), /welcome --self-test-pack/);
  }
  assert.throws(() => fakeHost(t, ({ stage, out }) => {
    if (stage === 'permissions') {
      mkdirSync(out);
      writeFileSync(join(out, 'report.json'), '{}');
    }
  }), /permissions rejected pack produced a report/);
});

test('回放改动图片或清单、写入无效 JSON 都须失败并清理', t => {
  for (const name of ['atlas.png', 'portrait.png', 'manifest.json']) {
    assert.throws(() => fakeHost(t, ({ stage, pack }) => {
      if (stage === 'wave') writeFileSync(join(pack, name), 'changed');
    }), /wave .*changed/);
  }
  assert.throws(() => fakeHost(t, ({ out }) => {
    mkdirSync(out);
    writeFileSync(join(out, 'report.json'), '{');
    return { status: 0 };
  }), /original missing or invalid report/);
});
