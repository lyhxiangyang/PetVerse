import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import test from 'node:test';
import { decode, tile } from '../../assets/tools/png.mjs';
import { authorBubble, bubbleStages } from '../bubble-preview.mjs';
import { bindings, bubbleKeys, checkBuiltinPlay, duration, read } from '../native-pack.mjs';
import { bubbleCases } from './bubble-cases.mjs';

test('96 组双向声明、默认、角色复用、别名和时长边界与实际核心逐项一致', () => {
  assert.deepEqual(bubbleKeys, ['bubble.lift', 'bubble.pop']);
  let accepted = 0, rejected = 0;
  for (const [name, manifest, valid] of bubbleCases()) {
    if (!valid) {
      assert.throws(() => bindings(manifest), { name: 'AssertionError' }, name);
      rejected++;
      continue;
    }
    const { event, manual, autonomy } = bindings(manifest);
    assert.deepEqual([manual, autonomy], [[], []]);
    for (const key of bubbleKeys) {
      if (!(key in manifest.events)) {
        assert.throws(() => event(key), /missing event/);
      } else {
        const action = event(key);
        assert.equal(action.id, manifest.events[key]);
        assert.ok(duration(action) >= 300 && duration(action) <= 1800, name);
      }
    }
    accepted++;
  }
  assert.deepEqual([accepted, rejected], [15, 81]);
});

test('正式动作追加在旧结尾之后，逐拍核对物理格、时长和减弱，省略双直绑也不靠动作名授予能力', () => {
  for (const [name, first, frames, still, totals] of [
    ['starmoon', 85, [[255, 59, 58, 218, 94], [198, 197, 189, 94]], [255, 189], [1250, 1000]],
    ['qingya', 96, [[214, 215, 216, 6], [217, 218, 219, 6]], [216, 218], [1130, 1100]],
  ]) {
    const m = read('assets/' + name + '/manifest.json');
    checkBuiltinPlay(m);
    const { event, manual, autonomy } = bindings(m);
    const physical = n => m.cellMap?.[n] ?? n;
    for (const [i, key] of bubbleKeys.entries()) {
      const a = event(key);
      const index = first + i - 1;
      assert.equal(a, m.actions[index]);
      assert.ok(!manual.includes(a) && !autonomy.includes(a));
      assert.deepEqual(a.frames.map(physical), frames[i]);
      assert.equal(physical(a.reduced), still[i]);
      assert.equal(duration(a), totals[i]);
      for (const patch of [{ reduced: 0 }, { frames: a.frames.toReversed() }, { ms: a.ms.toReversed() }]) {
        const copy = structuredClone(m);
        Object.assign(copy.actions[index], patch);
        assert.throws(() => checkBuiltinPlay(copy), /beats/);
      }
    }
    for (const key of bubbleKeys) delete m.events[key];
    const without = bindings(m);
    for (const key of bubbleKeys) assert.throws(() => without.event(key), /missing event/);
  }
});

test('独立作者包区分七种坏声明与七种摘要正确的坏画面，含仅减弱时才可见的错误', () => {
  const good = authorBubble('bubbleOnly');
  const { event } = bindings(good.manifest);
  assert.deepEqual(bubbleKeys.map(key => [event(key).id, duration(event(key))]), [['float', 300], ['splash', 1800]]);
  const bad = ['oldBubble', 'partialBubble', 'defaultBubble', 'sharedBubble', 'loopBubble', 'fastBubble', 'aliasBubble'];
  const pixel = ['sameBubble', 'mirrorBubble', 'nearBubble', 'emptyBubble', 'stillBubble', 'sameOutcome', 'sameStill'];
  assert.deepEqual(bubbleStages, ['bubbleOnly', ...bad, ...pixel]);
  for (const name of bad) assert.throws(() => bindings(authorBubble(name).manifest), name);
  for (const name of ['bubbleOnly', ...pixel]) {
    const { manifest, files } = authorBubble(name);
    bindings(manifest);
    assert.deepEqual({ ...manifest, sha256: {} }, { ...good.manifest, sha256: {} });
    for (const [file, bytes] of Object.entries(files)) {
      assert.equal(createHash('sha256').update(bytes).digest('hex'), manifest.sha256[file]);
    }
    const atlas = decode(files['atlas.png']);
    const cell = n => tile(atlas, n, manifest.cell).data;
    const [first, second, pop, end, still] = [1, 2, 3, 4, 5].map(cell);
    const blank = Buffer.alloc(first.length);
    assert.equal(pop.equals(blank), name === 'emptyBubble');
    assert.equal(still.equals(blank), name === 'stillBubble');
    assert.equal(first.equals(pop) && second.equals(end), name === 'sameOutcome');
    assert.equal(still.equals(end), name === 'sameStill');
    let same = 0, mirror = 0;
    for (let i = 0; i < first.length; i += 4) {
      if (first.readUInt32BE(i) !== second.readUInt32BE(i)) same++;
      if (first.readUInt32BE(i) !== second.readUInt32BE(i ^ (127 * 4))) mirror++;
    }
    assert.equal(same === 0, name === 'sameBubble');
    assert.equal(same === 1, name === 'nearBubble');
    assert.equal(mirror === 0, name === 'mirrorBubble');
  }
});
