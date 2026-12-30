// Independent, synthetic --self-test-pack reports. Only the official atlas,
// manifest and framework lines are read from the repository.
import assert from 'node:assert/strict';
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import test from 'node:test';
import { directory, readQingya } from '../../assets/tests/qingya.mjs';
import { encode, surface } from '../../assets/tools/png.mjs';
import { bindings, speech } from '../native-pack.mjs';
import { checkQingyaReport, qingyaVariant, testQingya } from '../test-qingya.mjs';

const pack = readQingya();
const times = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];

function fixture(mac) {
  const report = {
    passed: true, id: '75e07656-3743-44e9-9d76-f0a1153be1d3', default_name: '晴芽',
    cell: 256, columns: 14, rows: 16, baseline: 250, samples_ms: times,
    menu: ['击掌', '撑伞', '伞下听雨', '寄晴信', '嫩芽接雨', '伸懒腰', '踩水花'],
    end_clip: 'stomp', hold_tile: 11, alpha_hit: true, corner_passthrough: true, ledge_error_pt: 0,
    welcome_text: speech().welcome, greet_reply: speech().replies.greet[0].text, welcome_bubble: 1, greet_bubble: 1,
    proactive_available: false, proactive_options: 0, proactive_wake: 0, examples_drawn: 6,
  };
  if (mac) {
    Object.assign(report, {
      schema: 7, version: '1.6.0', ledge_error_104_pt: 0, greet_clip: 'wave', can_walk: true, can_run: true,
      menu_first_clips: ['offer', 'canopy', 'rain', 'post', 'raindrop', 'stretch', 'stomp'],
    });
  } else report.speech_queries = 0;

  // Fixed physical cells and absolute deadlines, independent of manifest
  // traversal. None of the sampled 400 ms sequences reaches the end.
  function trace(key, clip, first, deadlines) {
    const offsets = times.map(t => deadlines.findIndex(end => t < end));
    report[key + '_tiles'] = offsets.map(i => first + i);
    if (mac || key !== 'reduced') report[key + '_clip'] = clip;
    if (mac) {
      report[key + '_clips'] = times.map(() => clip);
      report[key + '_next_ms'] = times.map((t, i) => key === 'reduced' ? 250 : deadlines[offsets[i]] - t);
      report[key + '_flipped'] = key !== 'turned_zone';
    }
  }
  trace('menu', 'stomp', 27, [90, 210, 320, 380, 475]);
  trace('reduced', 'stomp', 35, [1075]);
  trace('face', 'tease', 84, [390, 670]);
  trace('zone', 'rain', 105, [220, 380, 740]);
  if (mac) {
    trace('turned_zone', 'rain', 105, [220, 380, 740]);
    trace('opposite', 'pat', 81, [155, 435]);
  }
  return report;
}

for (const [name, mac] of [['macOS', true], ['Windows', false]]) {
  test(name + ' 晴芽 1.6.0 专项回放保留原表演顺序、抓取、点区、物理格和时序，拒绝缺项或伪值', () => {
    const good = fixture(mac);
    checkQingyaReport(good, mac, pack);
    for (const [key, expected] of Object.entries(good)) {
      const reject = value => assert.throws(() => checkQingyaReport({ ...good, [key]: value }, mac, pack),
        new RegExp('晴芽 ' + key));
      reject(undefined);
      if (Array.isArray(expected)) {
        reject(expected.slice(1));
        for (const i of expected.keys()) reject(expected.with(i, null));
      } else {
        reject(typeof expected === 'boolean' ? Number(expected) : typeof expected === 'string' ? 'wrong' : -1);
      }
    }
    for (const rows of [11, 12, 13, 14, 15]) {
      assert.throws(() => checkQingyaReport({ ...good, rows }, mac, pack), /晴芽 rows/);
    }
    if (mac) {
      for (const version of ['1.0.0', '1.1.0', '1.2.0', '1.3.0', '1.4.0', '1.5.0']) {
        assert.throws(() => checkQingyaReport({ ...good, version }, mac, pack), /晴芽 version/);
      }
    }
  });
}

test('晴芽执行入口只向临时目录发送外包回放，拒绝角落不透明或空白的图', () => {
  const image = surface(96, 96);
  for (let y = 24; y < 72; ++y) {
    image.data.fill(255, 4 * (96 * y + 24), 4 * (96 * y + 72));
  }
  const valid = encode(image);
  image.data[3] = 255;
  const opaqueCorner = encode(image);
  const run = (face, corruptVariant = false) => {
    const outputs = [];
    let variant;
    try {
      testQingya('synthetic-host', (exe, args, options) => {
        const output = options.cwd;
        outputs.push(output);
        assert.equal(exe, 'synthetic-host');
        const report = fixture(process.platform === 'darwin');
        if (outputs.length === 1) {
          assert.deepEqual(args, ['--self-test-pack', directory, output]);
        } else {
          variant = args[1];
          assert.notEqual(variant, directory);
          assert.deepEqual(args, ['--self-test-pack', variant, output]);
          const m = JSON.parse(readFileSync(join(variant, 'manifest.json')));
          assert.deepEqual(m, qingyaVariant(pack.m));
          assert.deepEqual(m.actions.slice(0, 6).map(a => a.id),
            ['rainy.11', 'rainy.10', 'reunion.play', 'chain.repeat', 'chain.pair', 'rainy.9']);
          const { variants } = bindings(m);
          assert.deepEqual(variants('idle.play').map(a => a.id), ['canopy', 'raindrop']);
          assert.deepEqual(variants('idle.wave').map(a => a.id), ['post', 'wave']);
          assert.deepEqual(m.manual, pack.m.manual);
          assert.equal(bindings(m).event('bubble.lift').id, 'rainy.10');
          assert.equal(bindings(m).event('bubble.pop').id, 'rainy.11');
          assert.equal(bindings(m).event('cross.ready').id, 'rainy.7');
          assert.throws(() => bindings(m).event('cross.point'), /missing event/);
          assert.deepEqual(m.sha256, pack.m.sha256);
          report.id = 'a97dc731-c539-40fe-a690-3f28903f1fb1';
          report.default_name = '小雨';
          if (corruptVariant) report.zone_tiles[0] = -1;
        }
        assert.equal(options.timeout, 90_000);
        assert.equal(options.windowsHide, true);
        assert.equal(options.env.PV_PACK_TRACE, '1');
        writeFileSync(join(output, 'report.json'), JSON.stringify(report));
        writeFileSync(join(output, 'menu.png'), valid);
        writeFileSync(join(output, 'face.png'), face);
        return { status: 0 };
      });
      assert.equal(outputs.length, 2);
    } finally {
      assert.ok(outputs.length && outputs.every(output => !existsSync(output)), 'cleaned temporary output');
      if (variant) assert.ok(!existsSync(variant), 'cleaned temporary input');
    }
  };
  run(valid);
  assert.throws(() => run(valid, true), /晴芽 zone_tiles/);
  for (const bad of [opaqueCorner, encode(surface(96, 96)), encode(surface(95, 96))]) {
    assert.throws(() => run(bad), /face\.png/);
  }
});
