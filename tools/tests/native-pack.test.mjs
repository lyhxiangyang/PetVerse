import assert from 'node:assert/strict';
import test from 'node:test';
import { bindings, checkBuiltinPlay, duration, ledgeKeys, read } from '../native-pack.mjs';

const phases = ['ready', 'up', 'down'];
const idle = ['look', 'play', 'rest', 'hop', 'tidy', 'stretch', 'roll', 'wave', 'surprise'].map(k => 'idle.' + k);
const ids = idle.map((_, i) => 'show.' + i);

// Independent author clips use ordinary images from the small grid.
function author(...groups) {
  const m = read('assets/tests/fixtures/grid-a.json');
  m.actions.push(...ids.map(id => ({ id, frames: [0, 1], fps: 4 })));
  for (const [i, group] of groups.entries()) {
    const [ready, up, down] = phases.map((_, n) => 'clip.' + (i * 3 + n));
    m.actions.push(
      { id: ready, frames: [3, 2], ms: [135, 485] },
      { id: up, frames: [1, 4], fps: 8, loop: true },
      { id: down, frames: [2, 3], ms: [40, 1960] },
    );
    for (const [n, phase] of phases.entries()) m.events['roam.' + group + '.' + phase] = [ready, up, down][n];
  }
  m.actions.reverse();
  return m;
}

test('每组可独立声明，上升必须循环，准备恰为 620ms，下降上限含 2000ms', () => {
  for (const groups of [[], ['fly'], ['hop'], ['hop', 'fly']]) {
    const { event } = bindings(author(...groups));
    for (const group of ['fly', 'hop']) {
      const key = 'roam.' + group + '.';
      for (const [i, phase] of phases.entries()) {
        if (groups.includes(group)) {
          const action = event(key + phase);
          assert.equal(duration(action), [620, 250, 2000][i]);
          assert.equal(!!action.loop, i === 1);
        } else assert.throws(() => event(key + phase), /missing event/);
      }
    }
  }
});

test('半套、隐藏默认、反应借用、坏引用与片段专用选项不能授权飞跳', () => {
  for (const group of ['fly', 'hop']) {
    for (const phase of phases) {
      const m = author('fly', 'hop'), key = 'roam.' + group + '.' + phase;
      const id = m.events[key];
      const bad = value => assert.throws(() => bindings({ ...m, events: { ...m.events, [key]: value } }));
      const reactions = { calm: { clip: id, fx: 'none' } };
      for (const value of ['unknown', null, [id]]) bad(value);
      assert.throws(() => bindings({ ...m, reactions, events: { ...m.events, [key]: { reaction: 'calm' } } }));
      assert.throws(() => bindings({ ...m, defaults: { [key]: id } }), /default/);
      const changes = [{ gait: {} }, { stepFrames: 2 }, { acceptWindowMs: [0, 1000] },
        { autoJoin: { limit: 1, fps: 48 } }, { loop: phase !== 'up' }, { loop: 1 }];
      if (phase === 'ready') changes.push({ ms: [135, 484] }, { ms: [135, 486] }, { ms: [620] }, { ms: [0, 620] });
      if (phase === 'down') changes.push({ ms: [40, 1961] });
      for (const change of changes) {
        const actions = m.actions.map(a => a.id === id ? { ...a, ...change } : a);
        assert.throws(() => bindings({ ...m, actions }), key);
      }
      delete m.events[key];
      assert.throws(() => bindings(m), /direct binding/);
      assert.throws(() => bindings({ ...m, defaults: { [key]: id } }), /default/);
    }
  }
});

test('九项自主按事件码及清单顺序展开，首选与手动复用保持稳定', () => {
  const m = author();
  for (const [i, key] of [...idle.entries()].reverse()) m.events[key] = [ids[i]];
  assert.deepEqual(bindings(m).autonomy.map(a => a.id), ids);
  const ordered = ids.slice(0, 8).reverse();
  m.events = { 'pose.base': 'sit', 'idle.look': ordered };
  m.manual = [{ name: '合演', clip: ordered[0] }];
  const { event, variants, manual, autonomy } = bindings(m);
  assert.deepEqual(autonomy.map(a => a.id), ordered);
  assert.deepEqual(variants('idle.look'), autonomy);
  assert.deepEqual(variants('pose.base'), [event('pose.base')]);
  assert.throws(() => variants('idle.play'), /missing event/);
  assert.equal(event('idle.look'), autonomy[0]);
  assert.equal(manual[0], autonomy[0]);
});

test('同一玩耍意图四码总共至多八段，隐藏默认验证引用和角色但不计数', () => {
  const m = author();
  m.events['idle.hop'] = ids.slice(2, 4);
  m.events['idle.play'] = ids.slice(0, 2);
  m.events['idle.wave'] = ids.slice(6, 8);
  m.defaults = { 'idle.roll': ids[4], 'idle.wave': ids[0] };
  assert.deepEqual(bindings(m).autonomy.map(a => a.id), ['tap', ...ids.slice(0, 5), ...ids.slice(6, 8)]);
  assert.deepEqual(bindings(m).variants('idle.roll').map(a => a.id), [ids[4]]);
  assert.deepEqual(bindings(m).variants('idle.wave').map(a => a.id), ids.slice(6, 8));
  m.events['idle.roll'] = ids.slice(4, 6);
  assert.deepEqual(bindings(m).autonomy.map(a => a.id), ['tap', ...ids.slice(0, 8)]);
  m.events['idle.wave'].push(ids[8]);
  assert.throws(() => bindings(m), /play intent limit/);
  m.events['idle.wave'].pop();
  for (const value of ['unknown', 'sit', [ids[1]], { reaction: 'calm' }]) {
    assert.throws(() => bindings({ ...m, defaults: { 'idle.wave': value } }));
  }
});

test('自主数组只许 1 至 8 个有限片段字符串，解析后跨事件和反应去重', () => {
  const m = author();
  m.reactions = { calm: { clip: ids[0], fx: 'none' }, spark: { clip: ids[1], fx: 'spark' } };
  m.events['idle.look'] = { reaction: 'calm' };
  assert.equal(bindings(m).event('idle.look').id, ids[0]);
  const reject = events => assert.throws(() => bindings({ ...m, events: { ...m.events, ...events } }));
  for (const bad of [[], ids, [ids[0], ids[0]], ['unknown'], ['sit'], [null], [true], [{ reaction: 'calm' }],
    { reaction: 'spark' }]) reject({ 'idle.look': bad });
  for (const key of ['pose.base', 'idle.sleep', 'touch.pat', 'answer.hop', 'chat.greet', 'ride.left']) {
    reject({ [key]: [ids[1]] });
  }
  reject({ 'idle.rest': [ids[1], ids[0]] });
  assert.throws(() => bindings({ ...m, defaults: { 'idle.wave': ids[0] } }), /duplicate idle clip/);
});

test('未触发的特效不得占用飞跳片段，带特效的反应不能替代菜单动作', () => {
  const m = author('fly');
  m.reactions = { flash: { clip: m.events['roam.fly.down'], fx: 'spark' } };
  assert.throws(() => bindings(m), /incompatible clip reuse/);
  m.reactions.flash.clip = ids[0];
  m.manual = [{ name: '复演', reaction: 'flash' }];
  assert.throws(() => bindings(m), /manual fx/);
  m.reactions.flash.fx = 'none';
  assert.equal(bindings(m).manual[0].id, ids[0]);
});

test('次选变体和被遮蔽的默认片段均须有有效播放时长', () => {
  const m = author();
  const bad = m.actions.find(a => a.id === ids[0]);
  delete bad.fps;
  bad.ms = [60000, 1];
  m.events['idle.look'] = ['tap', bad.id];
  assert.throws(() => bindings(m), /idle.look duration/);
  m.events['idle.look'] = 'tap';
  m.defaults = { 'idle.look': bad.id };
  assert.throws(() => bindings(m), /idle.look duration/);
});

test('正式包保留六段飞跳和十段窗边动作的逐拍时序、原格和减弱代表格', () => {
  for (const pack of ['starmoon', 'qingya']) {
    const m = read('assets/' + pack + '/manifest.json');
    for (const action of m.actions.slice(pack === 'starmoon' ? 64 : 76)) {
      const ms = [...action.ms];
      ms[0]++;
      ms[1]--;
      for (const bad of [{ ms }, { frames: action.frames.toReversed() }, { reduced: 999 }, { mirror: 'fixed' }]) {
        const actions = m.actions.map(a => a === action ? { ...a, ...bad } : a);
        assert.throws(() => checkBuiltinPlay({ ...m, actions }), new RegExp(action.id));
      }
    }
  }
});

const short = ['ledge.hide', 'ledge.reveal', 'ledge.balance', 'cross.point'];
const long = ['ledge.fish', 'ledge.nap', 'corner.nest'];
const cross = ['cross.ready', 'cross.air', 'cross.land'];
const limits = new Map([
  ...short.map(k => [k, [300, 600]]), ...long.map(k => [k, [800, 1400]]),
  ['cross.ready', [420, 420]], ['cross.air', [300, 450]], ['cross.land', [350, 350]],
]);

function scenes(keys = ledgeKeys) {
  const m = author();
  for (const key of keys) {
    const id = 'custom.' + m.actions.length;
    const total = limits.get(key)[0];
    m.actions.unshift({ id, frames: [4, 1, 3], ms: [40, 40, total - 80] });
    m.events[key] = id;
  }
  return m;
}

test('穷举十项能力子集，藏探成对、跨窗三段齐备、指向可选，其余各自独立', () => {
  assert.deepEqual(new Set(ledgeKeys), new Set(limits.keys()));
  for (let bits = 0; bits < 1024; bits++) {
    const keys = ledgeKeys.filter((_, i) => bits & (1 << i));
    const m = scenes(keys), has = key => keys.includes(key);
    const valid = has('ledge.hide') === has('ledge.reveal') &&
      (cross.every(has) || (!cross.some(has) && !has('cross.point')));
    if (!valid) {
      assert.throws(() => bindings(m), /incomplete/);
      continue;
    }
    const { event } = bindings(m);
    for (const key of ledgeKeys) {
      if (has(key)) assert.equal(event(key).id, m.events[key]);
      else assert.throws(() => event(key), /missing event/);
    }
  }
  for (const key of ['cross.flight', 'corner.jump', 'ledge.star']) {
    const m = author();
    m.events[key] = 'tap';
    assert.throws(() => bindings(m), new RegExp(key));
  }
});

test('窗边片段按总时长和前两拍独立验限，拒绝重复、别名、越界、接缝、分区和循环', () => {
  for (const [key, [min, max]] of limits) {
    const m = scenes();
    const action = bindings(m).event(key);
    const update = change => ({ ...m, actions: m.actions.map(a => a === action ? { ...a, ...change } : a) });
    for (const first of [40, 100]) {
      for (const total of [min, max]) {
        bindings(update({ ms: [first, 40, total - first - 40], loop: false, mirror: 'follow' }));
      }
    }
    for (const bad of [
      { ms: [40, 40, min - 81] }, { ms: [40, 40, max - 79] }, { ms: [39, 41, min - 80] },
      { ms: [101, 40, min - 141] }, { ms: [41, 39, min - 80] },
      { ms: [min], frames: [0] }, { frames: [4, 4, 3] }, { frames: [1, 2, 6] },
      { frames: [-1, 2, 5] }, { reduced: 6 }, { loop: true }, { loop: 0 }, { mirror: 'never' },
      { zones: 'front' }, { pose: 'front' }, { autoJoin: {} }, { manualJoin: {} },
      { gait: {} }, { stepFrames: 2 }, { acceptWindowMs: [0, 800] },
    ]) assert.throws(() => bindings(update(bad)), key);
    assert.throws(() => bindings({ ...m, cellMap: [0, 1, 2, 3, 1, 5] }), /first two cells/);
  }
  const m = scenes(['ledge.fish']);
  const action = bindings(m).event('ledge.fish');
  delete action.ms;
  action.fps = 25;
  action.frames = Array.from({ length: 20 }, (_, i) => i % 2);
  bindings(m);
  action.frames.push(0);
  action.fps = 26;
  assert.throws(() => bindings(m), /first two beats/);
});

test('十项只许 events 独立直绑，拒绝隐藏默认、具名反应、菜单复用和同类片段借用', () => {
  for (const key of ledgeKeys) {
    const m = scenes(), id = m.events[key];
    const reactions = { blank: { clip: id }, spark: { clip: id, fx: 'spark' } };
    for (const [name, reaction] of Object.entries(reactions)) {
      const named = { [name]: reaction };
      assert.throws(() => bindings({ ...m, reactions: named }), key);
      assert.throws(() => bindings({ ...m, reactions: named, events: { ...m.events, [key]: { reaction: name } } }), key);
    }
    for (const bad of [null, [id], 'missing', 'tap']) {
      assert.throws(() => bindings({ ...m, events: { ...m.events, [key]: bad } }), key);
    }
    assert.throws(() => bindings({ ...m, manual: [{ name: '复用', clip: id }] }), /manual incompatible/);
    assert.throws(() => bindings({ ...m, defaults: { [key]: id } }), /default/);
    assert.throws(() => bindings({ ...m, events: { ...m.events, 'idle.play': id } }), /incompatible/);
    delete m.events[key];
    assert.throws(() => bindings({ ...m, defaults: { [key]: id } }), /default/);
  }
  const m = scenes();
  m.events['ledge.nap'] = m.events['ledge.fish'];
  assert.throws(() => bindings(m), /incompatible clip reuse/);
});
