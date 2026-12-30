// Synthetic reports and process results only. Never launch a desktop host.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, join } from 'node:path';
import test from 'node:test';
import { decode, tile } from '../../assets/tools/png.mjs';
import { bindings, ledgeKeys } from '../native-pack.mjs';
import { checkStarReport, starCases, testStarExtension } from '../test-star-extension.mjs';

const read = path => JSON.parse(readFileSync(path, 'utf8'));
const star = read('assets/starmoon/manifest.json');
const framework = read('libs/pet-core/src/speech/zh-CN.json');
const samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];
const sneeze = [189, 189, 189, 189, 189, 191, 191, 191, 191, 192, 192, 192, 192, 193, 193];
const pat = [206, 18, 18, 18, 18, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21];
const wave = [134, 134, 134, 134, 134, 136, 136, 136, 137, 138, 138, 139, 139, 139, 139];
const menu = ['击掌', '洗脸', '伸懒腰', '打滚', '扇翅膀', '星星喷嚏'];
const mac = process.platform === 'darwin';
const platform = (schema, version) => mac ? { schema, version, ledge_error_104_pt: 0 } : { speech_queries: 0 };
const common = {
  ...platform(7, '0.14.0'),
  passed: true, id: star.packId, default_name: '星月', cell: 256, columns: 16, rows: 16, baseline: 250,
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
    ...common, ...platform(7, '1.0.0'), id: 'fdf438e6-f6fa-4b49-8fc1-3de0fed70e15', default_name: '单帧', menu: [], menu_tiles: [],
    menu_clip: '', reduced_tiles: [], hold_tile: 94,
  },
};
reports.variants = { ...reports.original, id: '4c007f98-3612-45ea-82be-2f8e270a72c8', default_name: '小跳' };
reports.solo = {
  ...reports.minimal, ...platform(6, '1.0.0'), id: '9206a0aa-1b23-4b82-af52-d41702ee47c8', default_name: '色块',
  cell: 128, columns: 3, rows: 1, baseline: 112, hold_tile: 0,
};
reports.bridge = { ...reports.solo, id: '1c2a3bb2-6ba8-476b-a236-0d14e30bf1f2' };

const bubbleCases = ['bubbleOnly', 'oldBubble', 'partialBubble', 'defaultBubble', 'sharedBubble', 'loopBubble',
  'fastBubble', 'aliasBubble', 'sameBubble', 'mirrorBubble', 'nearBubble', 'emptyBubble', 'stillBubble', 'sameOutcome',
  'sameStill'];
reports.bubbleOnly = {
  ...reports.solo, ...platform(7, '1.0.0'), id: 'd849ea88-47ad-495c-9c7d-e8399e83f1e4', default_name: '风铃', rows: 2,
};

const chainCases = ['leftChain', 'repeatOnly', 'oldChain', 'partialChain', 'openEdge', 'shadowed',
  'defaultPart', 'ordinaryHole', 'reducedHole', 'equalBeats'];
function chainReport(pair, desktop) {
  const touched = [4, 4, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 0, 0, 0];
  const report = {
    ...reports.solo, id: 'e290b1b3-fd6e-4aa1-9eda-386ff917b92c', default_name: '纸船', rows: 2, hold_tile: 2,
    face_clip: 'touch', face_tiles: touched, zone_clip: 'touch', zone_tiles: touched, end_clip: 'base',
  };
  if (!desktop) return { ...report, speech_queries: 0, chain_probes: pair ? 2 : 1 };
  Object.assign(report, {
    schema: 7, version: '1.0.0', ledge_error_104_pt: 0, face_flipped: false, zone_flipped: false,
    turned_zone_flipped: true, turned_zone_clip: 'touch', turned_zone_tiles: touched,
    opposite_clip: 'base', reunion_clip: '',
  });
  for (const probe of ['face', 'zone', 'turned_zone']) {
    report[probe + '_clips'] = samples.map(t => t < 400 ? 'touch' : 'base');
    report[probe + '_next_ms'] = samples.map(t => t === 400 ? (probe === 'face' && !pair ? 0 : 6000) :
      [60, 180, 320, 400].find(end => end > t) - t);
  }
  return report;
}
reports.leftChain = chainReport(true, mac);
reports.repeatOnly = chainReport(false, mac);

test('星月只追加片段、部位、事件绑定和表演，不更换身份、素材、话术或时钟', () => {
  const { valid } = starCases();
  assert.deepEqual(valid.original, star);
  assert.equal(star.schema, 7);
  assert.equal(star.version, '0.14.0');
  assert.equal(star.actions.length, 86);
  const extended = structuredClone(valid.wave);
  assert.equal(extended.actions.length, 87);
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

test('改名换序的作者包只绑定短跳，两个玩耍变体保持顺序，移除拨星应答', () => {
  const { valid: { variants } } = starCases();
  const { event, autonomy } = bindings(variants);
  assert.notEqual(variants.packId, star.packId);
  assert.deepEqual(variants.sha256, star.sha256);
  assert.equal(variants.actions[0].id, 'h.wave');
  assert.equal(event('idle.play').id, 'h.starplay');
  assert.equal(event('bubble.lift').id, 'breeze.0');
  assert.equal(event('bubble.pop').id, 'breeze.1');
  assert.deepEqual(autonomy.map(a => a.id), ['idle.look', 'h.starplay', 'h.wave', 'idle.rest', 'h.pounce',
    'idle.wash', 'idle.yawn', 'play.roll', 'h.flutter', 'h.sneeze']);
  for (const phase of ['ready', 'up', 'down']) {
    assert.equal(event('roam.hop.' + phase).id, 'spring.' + phase);
    assert.throws(() => event('roam.fly.' + phase), /missing event/);
  }
  assert.throws(() => event('answer.spark'), /missing event/);
  for (const key of ledgeKeys) assert.throws(() => event(key), /missing event/);
});

test('九份回放均交实显欢迎与招呼，点区和菜单逐毫秒对照，单姿态仍能读示例', () => {
  for (const [stage, report] of Object.entries(reports)) {
    checkStarReport(stage, report);
    const reject = (key, wrong) => assert.throws(() => checkStarReport(stage, { ...report, [key]: wrong }),
      new RegExp(stage + ' ' + key));
    for (const key of Object.keys(report)) reject(key, undefined);
    for (const [key, wrong] of Object.entries({
      id: 'H.starmoon', welcome_text: '替换欢迎', greet_reply: '替换问候', welcome_bubble: 3, greet_bubble: 4,
      proactive_available: true, proactive_options: 1, proactive_wake: 1, examples_drawn: false,
      menu: report.menu === menu ? reports.wave.menu : menu, ledge_error_pt: '0',
    })) reject(key, wrong);
    for (const key of ['samples_ms', 'menu_tiles', 'face_tiles', 'zone_tiles', 'reduced_tiles']) {
      const values = report[key];
      if (!values) continue;
      reject(key, [...values, 0]);
      for (const i of values.keys()) reject(key, values.with(i, String(values[i])));
    }
  }
});

test('左向作者包按两端实际回放字段核对已呈现提示、镜像、承托和预览权限', () => {
  for (const stage of ['leftChain', 'repeatOnly']) {
    const pair = stage === 'leftChain';
    for (const darwin of [false, true]) {
      const report = chainReport(pair, darwin);
      const verify = changes => checkStarReport(stage, { ...report, ...changes }, darwin);
      verify({});
      for (const hold_tile of [0, 1, 3, 4, 5, '2', undefined]) {
        assert.throws(() => verify({ hold_tile }), new RegExp(stage + ' hold_tile'));
      }
      const bad = darwin ? {
        schema: 6, ledge_error_104_pt: 1e-4, face_flipped: true, turned_zone_flipped: false,
        zone_next_ms: report.zone_next_ms.with(-1, 0), face_next_ms: report.face_next_ms.with(-1, pair ? 0 : 6000),
        turned_zone_clips: report.turned_zone_clips.with(14, 'touch'), reunion_clip: 'touch',
      } : { speech_queries: 1, chain_probes: pair ? 1 : 2 };
      for (const [key, value] of Object.entries(bad)) {
        assert.throws(() => verify({ [key]: value }), new RegExp(stage + ' ' + key));
      }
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
      const stage = basename(out);
      const scene = ['solo', 'bridge', 'sameArt', 'mirrorArt', ...chainCases, ...bubbleCases].includes(stage);
      assert.equal(pack, join(scratch, scene ? 'author-' + stage : 'starmoon'));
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
    instance: 'instance_id', hash: 'sha256', schema4: 'schema', schema5: 'schema',
  };
  const mutations = {
    partialFly: 'events', partialHop: 'events', badReady: 'actions', finiteUp: 'actions',
    loopingDown: 'actions', longDown: 'actions', badReference: 'events', duplicateIdle: 'events',
    idleObject: 'events', hiddenMotion: 'defaults',
    partialHide: 'events', partialCross: 'events', hiddenLedge: 'defaults', reusedLedge: 'events',
    aliasedLedge: 'actions', lateCross: 'actions', loopingAir: 'actions', shortBeat: 'actions',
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
    if (stage === 'schema5') assert.equal(m.schema, 5);
    if (stage in mutations) {
      const key = mutations[stage];
      assert.deepEqual(m, { ...star, [key]: m[key] });
      assert.throws(() => bindings(m), stage);
    }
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
  assert.deepEqual(runs, ['original', 'wave', 'minimal', 'variants', ...Object.keys(changes),
    'partialEcho', 'shortSwing', ...Object.keys(mutations), 'solo', 'bridge', 'sameArt', 'mirrorArt', ...chainCases, ...bubbleCases]);
});

test('最小作者包独立直绑，坏图对照保留真摘要和不同物理格，仅改变第二拍画面', t => {
  let solo;
  fakeHost(t, ({ stage, m, pack }) => {
    if (!['solo', 'bridge', 'sameArt', 'mirrorArt'].includes(stage)) return;
    const { event } = bindings(m);
    const keys = stage === 'bridge' ? ['cross.ready', 'cross.air', 'cross.land'] : ['ledge.fish'];
    assert.deepEqual(new Set(Object.keys(m.events)), new Set(['pose.base', ...keys]));
    for (const key of keys) assert.deepEqual(event(key).frames, [1, 2]);
    for (const [file, hash] of Object.entries(m.sha256)) {
      assert.equal(createHash('sha256').update(readFileSync(join(pack, file))).digest('hex'), hash);
    }
    const atlas = decode(readFileSync(join(pack, 'atlas.png')));
    const left = tile(atlas, 1, 128).data, right = tile(atlas, 2, 128).data;
    const mirrored = Buffer.alloc(left.length);
    for (let i = 0; i < 128 * 128; i++) mirrored.writeUInt32BE(left.readUInt32BE(i * 4), (i ^ 127) * 4);
    assert.ok(!mirrored.equals(left));
    if (stage === 'solo') solo = m;
    if (stage === 'sameArt' || stage === 'mirrorArt') {
      assert.deepEqual(m, { ...solo, sha256: m.sha256 });
      assert.ok(right.equals(stage === 'sameArt' ? left : mirrored));
    } else assert.ok(!right.equals(left) && !right.equals(mirrored));
  });
});

test('坏包必须明确拒绝，成功、崩溃、超时或仍产报告都不通过', t => {
  for (const invalid of ['schema4', 'schema5', 'partialEcho', 'shortSwing', 'partialFly', 'longDown',
    'duplicateIdle', 'partialCross', 'aliasedLedge', 'sameArt', 'mirrorArt', 'reducedHole', 'partialChain',
    'partialBubble', 'mirrorBubble', 'nearBubble', 'sameOutcome', 'sameStill']) {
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
