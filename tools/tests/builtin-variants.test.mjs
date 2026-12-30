import assert from 'node:assert/strict';
import test from 'node:test';
import { checkBuiltinEvents, events } from '../builtin-events.mjs';
import { bindings, duration, read } from '../native-pack.mjs';

const rain = read('assets/qingya/manifest.json');
const star = read('assets/starmoon/manifest.json');
const groups = [
  [1202, 'idle.play', 10, [30, 27], ['raindrop', 'canopy'], [1720, 2300]],
  [1208, 'idle.wave', 25, [8, 32], ['wave', 'post'], [1000, 2480]],
];

function reject(pack, change, label) {
  const m = structuredClone(pack);
  change(m);
  assert.throws(() => checkBuiltinEvents(m), { name: 'AssertionError' }, label);
}

test('晴芽仅两组自主数组，102 码按所属包核对每项动作号、时长和接缝', () => {
  checkBuiltinEvents(star);
  checkBuiltinEvents(rain);
  const { variants, autonomy, manual } = bindings(rain);
  const code = a => rain.actions.indexOf(a) + 1;
  assert.deepEqual(autonomy.map(code), [11, 30, 27, 28, 33, 66, 29, 67, 8, 32, 68]);
  assert.deepEqual(manual.map(code), [14, 27, 31, 32, 30, 29, 33]);
  assert.deepEqual(events.filter(([, key, , value]) => key !== 'manual' && Array.isArray(value)),
    groups.map(row => row.slice(0, 4)));
  for (const [, key, old, codes, ids, times] of groups) {
    assert.deepEqual(bindings(star).variants(key), [star.actions[old - 1]]);
    assert.deepEqual(rain.events[key], ids);
    const choices = variants(key);
    assert.deepEqual(choices.map(code), codes);
    assert.deepEqual(choices.map(duration), times);
    const { autoJoin, ms } = choices[1];
    const longest = Math.ceil(autoJoin.limit * 1000 / autoJoin.fps);
    assert.deepEqual([longest, ms[0] - longest], key === 'idle.play' ? [80, 20] : [167, 63]);
  }
});

test('站姿过渡的首格在 60 Hz 全相位可见，旧撑伞值恰在 0 和 33 毫秒漏采', () => {
  // Display ticks in each 50 ms period. The transition shares the first
  // beat's clock, and sampling its upper bound already sees the next cel.
  const phases = Array.from({ length: 50 }, (_, i) => i);
  function missed({ autoJoin: { limit, fps }, ms }) {
    const start = Math.ceil(limit * 1000 / fps);
    return phases.filter(p => {
      for (let t = start; t < ms[0]; ++t) if ([0, 16, 33].includes((p + t) % 50)) return false;
      return true;
    });
  }
  const { variants } = bindings(rain);
  const canopy = variants('idle.play')[1];
  assert.deepEqual(missed({ ...canopy, autoJoin: { limit: 4, fps: 48 } }), [0, 33]);
  assert.deepEqual(missed(canopy), []);
  assert.deepEqual(missed(variants('idle.wave')[1]), []);
});

for (const [, key, starCode, codes, ids] of groups) {
  test(key + ' 拒绝缺失、单值、多项、重复、错序、串组、默认和命名反应替代', () => {
    const [first, second] = ids;
    const other = key === 'idle.play' ? 'idle.wave' : 'idle.play';
    reject(rain, m => { delete m.events[key]; }, 'missing');
    for (const value of [first, second, [], [first], [second], [first, second, 'rain'], [first, first],
      [second, second], [second, first], [first, 'rain'], [first, 'absent'], [first, { reaction: 'alias' }]]) {
      reject(rain, m => { m.events[key] = value; }, JSON.stringify(value));
    }
    reject(rain, m => {
      [m.events[key][1], m.events[other][1]] = [m.events[other][1], m.events[key][1]];
    }, 'swapped secondary clips');
    reject(rain, m => { m.defaults[key] = second; }, 'hidden default');
    reject(rain, m => { delete m.events[key]; m.defaults[key] = first; }, 'default only');
    reject(rain, m => { m.reactions.alias = { clip: second }; m.events[key] = { reaction: 'alias' }; }, 'alias');
    reject(rain, m => { m.events['chat.greet'] = second; }, 'other event');
    reject(rain, m => { m.events['idle.look'] = ['glance']; }, 'third array');
    reject(rain, m => { m.manual[0].name = '换名'; }, 'manual label');
    reject(rain, m => { m.version = '1.5.0'; }, 'old version');
  });

  test(key + ' 动作顺序、每拍实格、等长改拍、减弱、姿态与过渡逐一拒绝', () => {
    const [a, b] = codes.map(n => n - 1);
    reject(rain, m => { [m.actions[a], m.actions[b]] = [m.actions[b], m.actions[a]]; }, 'action order');
    for (const index of [a, b]) {
      const clip = rain.actions[index];
      for (const i of clip.frames.keys()) {
        reject(rain, m => { m.actions[index].frames[i] = 0; }, clip.id + ' wrong visible cell ' + i);
        reject(rain, m => { m.actions[index].frames[i] = 223; }, clip.id + ' padding ' + i);
        reject(rain, m => {
          const { ms } = m.actions[index];
          ms[i]++;
          ms[(i + 1) % ms.length]--;
        }, clip.id + ' wrong beat ' + i);
      }
      for (const change of [{ reduced: 0 }, { reduced: 220 }, { pose: 'standing' }, { loop: true },
        { zones: 'seated' }, { mirror: 'never' }, { autoJoin: { limit: 2, fps: 48 } },
        { manualJoin: { limit: 2, fps: 48 } }]) {
        reject(rain, m => { Object.assign(m.actions[index], change); }, clip.id + ' ' + JSON.stringify(change));
      }
      for (const field of ['autoJoin', 'manualJoin'].filter(name => name in clip)) {
        reject(rain, m => { delete m.actions[index][field]; }, clip.id + ' missing ' + field);
      }
    }
    reject(rain, m => { m.actions[b].autoJoin.fps = key === 'idle.play' ? 24 : 48; }, 'wrong transition');
    if (key === 'idle.play') reject(rain, m => { m.actions[b].autoJoin.fps = 48; }, '16 ms first cel');
    reject(rain, m => { m.transitions.path[7] = 220; }, 'blank transition');
    reject(rain, m => { m.transitions.poses.standing--; }, 'short path');
    reject(rain, m => { m.sha256['atlas.png'] = star.sha256['atlas.png']; }, 'foreign art');
    reject(rain, m => { m.cellMap = Array.from({ length: 224 }, () => 7); }, 'aliases');
  });

  test(key + ' 星月保持单值，不能借用晴芽动作或伪装成原动作', () => {
    reject(star, m => { m.events[key] = [m.events[key]]; }, 'singleton array');
    reject(star, m => { m.events[key] = [m.events[key], 'touch.hover']; }, 'valid external variants');
    reject(star, m => { m.events[key] = ids; }, 'borrowed array');
    reject(star, m => {
      m.actions[starCode - 1] = { ...rain.actions[codes[1] - 1], id: m.events[key] };
    }, 'renamed borrowed clip');
    reject(rain, m => { m.packId = star.packId; }, 'star UUID');
  });
}
