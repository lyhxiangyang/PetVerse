import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import test from 'node:test';
import { decode, tile } from '../../assets/tools/png.mjs';
import { checkBuiltinEvents } from '../builtin-events.mjs';
import { authorChain } from '../chain-preview.mjs';
import { bindings, chainKeys, duration, hitPart, read } from '../native-pack.mjs';

const boat = authorChain('leftChain').manifest;
const changed = (change, source = boat) => {
  const copy = structuredClone(source);
  change(copy);
  return copy;
};
const reject = (change, pattern) => assert.throws(() => bindings(changed(change)), pattern);

test('schema 6 与不带规则的 7 均不靠片段名获得接龙，单组可独立启用', () => {
  assert.deepEqual(chainKeys, ['chain.pair', 'chain.repeat']);
  for (const schema of [6, 7]) {
    for (const mask of [0, 1, 2, 3]) {
      const m = structuredClone(boat);
      m.schema = schema;
      m.chains = m.chains.filter((_, i) => mask & (1 << i));
      if (!mask) delete m.chains;
      for (const [i, key] of chainKeys.entries()) if (!(mask & (1 << i))) delete m.events[key];
      if (mask && schema === 6) {
        assert.throws(() => bindings(m), /chains/);
        delete m.chains;
        assert.throws(() => bindings(m), /incomplete/);
        continue;
      }
      const { event } = bindings(m);
      for (const [i, key] of chainKeys.entries()) {
        if (mask & (1 << i)) {
          assert.equal(duration(event(key)), i ? 1800 : 550);
          assert.throws(() => bindings(changed(x => { delete x.events[key]; }, m)), /incomplete/);
        } else {
          assert.throws(() => event(key), /missing event/);
          const events = { ...m.events, [key]: boat.events[key] };
          assert.throws(() => bindings({ ...m, events }), /incomplete/);
        }
      }
    }
  }
  reject(m => { m.events['chain.other'] = 'touch'; }, /unknown/);
  reject(m => { m.chains = []; }, /chain count/);
  reject(m => { m.chains = null; }, /chain count/);
  reject(m => { m.chains.push(m.chains[0]); }, /duplicate/);
});

test('十六个来源可共用动作和成对结尾，去重按原部位，规则字段和五种标记精确匹配', () => {
  const m = structuredClone(boat);
  for (let i = 0; i < 15; ++i) {
    const part = 'fin-' + i;
    m.events['touch.part.' + part] = 'touch';
    m.zones.deck.push({ part, rect: [i / 16, .1, (i + 1) / 16, .2] });
    m.chains.push({ ...m.chains[0], from: part });
    if (i === 13) bindings(m);
  }
  assert.throws(() => bindings(m), /chain count/);
  for (const mark of ['feather', 'star', 'drop', 'ripple', 'ring']) {
    bindings(changed(x => { x.chains[0].mark = mark; }));
  }
  for (const key of ['at', 'from', 'to', 'mark']) reject(x => { delete x.chains[0][key]; }, /chain fields/);
  reject(x => { x.chains[0].event = 1802; }, /chain fields/);
  reject(x => { x.chains[0].mark = 'sun'; }, /chain mark/);
  for (const at of [[], [.288], [.288, .7, .7], ['.288', .7], [.288, true], [0, .7], [1, .7], [.2, 1], [.2, NaN]]) {
    reject(x => { x.chains[0].at = at; }, /chain coordinates/);
  }
});

test('原画可朝左，锚点只按实显镜像一次，按首区、同名二区和闭边界命中', () => {
  assert.ok(1 - (1 - .288) > .288);
  for (const facing of ['left', 'right']) {
    const m = { ...boat, facing };
    const { event } = bindings(m);
    assert.equal(event('touch.part.bow'), event('touch.part.flag'));
    for (const flip of [false, true]) {
      const x = u => flip ? 1 - u : u;
      const group = m.zones.deck;
      for (const u of [.288, .32]) {
        assert.equal(hitPart(group, x(u), .7, flip), 'bow');
        assert.equal(hitPart(group, x(u), .8, flip), undefined);
        for (const size of [96, 104]) {
          const center = n => (Math.floor(n * size) + .5) / size;
          assert.equal(hitPart(group, center(x(u)), center(.7), flip), 'bow');
        }
      }
      assert.equal(hitPart(group, x(.43), .42, flip), 'flag');
      assert.equal(hitPart(group, x(.68), .72, flip), undefined);
    }
  }
  for (const stage of ['openEdge', 'shadowed']) assert.throws(() => bindings(authorChain(stage).manifest), /anchor/);
  reject(m => { m.chains[0].at = [.43, .42]; }, /anchor/);
  reject(m => { m.zones.deck[2].closed[2] = 1; }, /closed/);
  reject(m => { m.zones.deck[2].rect[2] = .1; }, /rect/);
  reject(m => { delete m.actions[0].zones; }, /base zones/);
  reject(m => { m.facing = 'auto'; }, /facing/);
  reject(m => { m.hit = 'square'; }, /hit/);
});

test('首击可来自其它可触姿态，承托外的飞行、被遮住的区、无入口循环和隐藏默认不能授权', () => {
  const m = structuredClone(boat);
  m.zones.side = m.zones.deck.splice(0, 1);
  m.actions.push({ id: 'side', frames: [2, 0], fps: 4, zones: 'side' });
  const withKey = key => ({ ...m, events: { ...m.events, [key]: 'side' } });
  for (const key of ['pose.stand', 'touch.pat', 'hover.greet', 'land', 'land.soft', 'reunion.calm']) {
    bindings(withKey(key));
  }
  for (const key of ['air.fall', 'edge.hang', 'drag.hold', 'chat.open', 'touch.part.flag', 'pose.fake', 'idle.unknown']) {
    assert.throws(() => bindings(withKey(key)), /chain endpoint/);
  }
  bindings({ ...m, manual: [{ name: '展开', clip: 'side' }] });
  bindings({ ...m, events: { ...m.events, 'idle.play': ['touch', 'side'] } });
  bindings(withKey('touch.part.bow'));
  assert.throws(() => bindings({ ...m, defaults: { 'touch.pat': 'side' },
    events: { ...m.events, 'touch.pat': 'touch' } }), /chain endpoint/);
  reject(x => { x.zones.deck.unshift({ part: 'blank', rect: [0, 0, 1, .55] }); }, /chain endpoint/);
});

test('命名反应保留触摸特效，拒绝默认替代、无片段、无效格、循环和过长触摸', () => {
  const named = changed(m => {
    m.reactions.seated = { clip: 'base' };
    m.events['pose.base'] = { reaction: 'seated' };
  });
  assert.equal(bindings(named).event('pose.base').id, 'base');
  assert.deepEqual(Object.values(boat.reactions).map(r => r.fx), ['spark', 'heart']);
  for (const part of ['flag', 'bow']) {
    const key = 'touch.part.' + part;
    bindings(changed(m => { m.events[key] = 'touch'; }));
    reject(m => { delete m.events[key]; m.defaults = { [key]: 'touch' }; }, /chain endpoint/);
    reject(m => { delete m.reactions[m.events[key].reaction].clip; }, /reaction clip/);
    reject(m => { m.events[key].reaction = ['shine']; }, /reaction/);
    reject(m => { m.events[key] = ['touch']; }, /variants/);
  }
  bindings(changed(m => { m.actions[1].ms[3] = 2680; }));
  for (const bad of [{ loop: true }, { ms: [60, 120, 140, 2681] }, { ms: [60, 0, 120, 80] },
    { frames: [1, 2, 3, 6] }, { reduced: 6 }, { stepFrames: 1 }]) {
    reject(m => Object.assign(m.actions[1], bad));
  }
});

test('收尾只接受独立直绑，核对首两实格、减弱、逐拍毫秒、FPS 进位和总长', () => {
  for (const [i, key] of chainKeys.entries()) {
    const id = boat.events[key];
    for (const entry of [[id], { reaction: 'shine' }, 'touch', 'missing', null]) {
      reject(m => { m.events[key] = entry; });
    }
    reject(m => { m.reactions.alias = { clip: id }; }, /reaction/);
    reject(m => { m.defaults = { [key]: id }; }, /default/);
    reject(m => { m.manual = [{ name: '重复', clip: id }]; }, /incompatible/);
    reject(m => { m.events[chainKeys[1 - i]] = id; }, /incompatible/);
    reject(m => { m.events['idle.rest'] = id; }, /incompatible/);
    const update = options => m => Object.assign(m.actions[2 + i], options);
    for (const bad of [
      { loop: true }, { pose: 'base' }, { mirror: 'never' }, { zones: 'deck' }, { gait: {} },
      { autoJoin: {} }, { manualJoin: {} }, { acceptWindowMs: [0, 400] }, { stepFrames: 2 },
      { frames: [4, 4, 1] }, { reduced: 6 }, { frames: [5], ms: [550] }, { frames: [0, -1, 1] },
      { ms: [59, 81, 410] }, { ms: [181, 80, 410] }, { ms: [61, 79, 410] },
      { ms: [60, 80, 409] }, { ms: [180, 80, 1541] },
    ]) reject(update(bad));
    reject(m => { m.cellMap = [0, 1, 2, 3, 3, 3]; }, /first two cells/);
    const fps = n => m => {
      const a = m.actions[2 + i];
      delete a.ms;
      Object.assign(a, { fps: n, frames: [3, 4, 3, 4, 3, 4, 0, 1] });
    };
    bindings(changed(fps(12)));
    reject(fps(13), /first two beats/);
  }
});

test('光栅反例保持清单可编译与摘要一致，仅替换普通格、独立减弱格或第二拍', () => {
  for (const stage of ['leftChain', 'ordinaryHole', 'reducedHole', 'equalBeats']) {
    const { manifest: m, files } = authorChain(stage);
    const { event } = bindings(m);
    assert.deepEqual(m, { ...boat, sha256: m.sha256 });
    for (const [name, png] of Object.entries(files)) {
      assert.equal(createHash('sha256').update(png).digest('hex'), m.sha256[name]);
    }
    const atlas = decode(files['atlas.png']);
    const frame = i => tile(atlas, i, 128).data;
    const [u, v] = m.chains[0].at;
    const alpha = i => frame(i)[(Math.floor(v * 128) * 128 + Math.floor(u * 128)) * 4 + 3];
    const base = event('pose.base');
    assert.equal(alpha(base.frames[0]), stage === 'ordinaryHole' ? 0 : 255);
    assert.equal(alpha(base.reduced), stage === 'reducedHole' ? 0 : 255);
    const [a, b] = event('chain.pair').frames;
    assert.notEqual(a, b);
    assert.equal(frame(a).equals(frame(b)), stage === 'equalBeats');
  }
});

test('锁定两包的顺序、配对、首段、重逢、四种重点邀请和减弱格', () => {
  for (const name of ['starmoon', 'qingya']) {
    const m = read('assets/' + name + '/manifest.json');
    checkBuiltinEvents(m);
    const bad = change => assert.throws(() => checkBuiltinEvents(changed(change, m)));
    bad(p => { p.chains.reverse(); });
    bad(p => { p.chains[0].at[0] += .001; });
    bad(p => { p.chains[1].mark = 'ring'; });
    bad(p => { p.events = Object.fromEntries(Object.entries(p.events).toReversed()); });
    const { event } = bindings(m);
    const first = name === 'starmoon' ? { wing: 1000, paw: 400 } : { umbrella: 2440, sprout: 1720, boots: 915 };
    for (const [part, ms] of Object.entries(first)) {
      const a = event('touch.part.' + part);
      assert.equal(duration(a), ms);
      bad(p => { p.actions[m.actions.indexOf(a)].reduced = 0; });
      bad(p => {
        const action = p.actions[m.actions.indexOf(a)];
        if (action.ms) action.ms[0]++;
        else action.fps++;
      });
    }
    for (const key of [...chainKeys, 'reunion.calm', 'reunion.play', 'answer.cozy', 'answer.look', 'answer.tap', 'answer.stretch']) {
      const a = event(key);
      assert.ok(duration(a) > 0 && !a.loop && Number.isInteger(a.reduced));
      bad(p => { p.actions[m.actions.indexOf(a)].reduced = 0; });
      bad(p => {
        const action = p.actions[m.actions.indexOf(a)];
        if (action.ms) {
          action.ms[0]++;
          action.ms[1]--;
        } else action.fps++;
      });
    }
  }
});
