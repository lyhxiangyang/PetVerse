import assert from 'node:assert/strict';
import test from 'node:test';
import { bindings, checkBuiltinPlay, duration, read } from '../native-pack.mjs';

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
  const { event, manual, autonomy } = bindings(m);
  assert.deepEqual(autonomy.map(a => a.id), ordered);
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

test('正式包的准备分拍、上升原格、下降收势和减弱代表格不可挪用', () => {
  for (const pack of ['starmoon', 'qingya']) {
    const m = read('assets/' + pack + '/manifest.json');
    for (const action of m.actions.slice(-6)) {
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
