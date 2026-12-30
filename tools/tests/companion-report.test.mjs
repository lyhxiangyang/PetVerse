import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { copy, decode, encode, surface } from '../../assets/tools/png.mjs';
import { checkCompanion, checkCompanionImages } from '../check-native-report.mjs';
import { checkCompanionSupport } from '../companion-report.mjs';
import { doublePixels, sourceCell } from './cell-fixtures.mjs';
import { alignedBody, body, companion, companionPictures, draw } from './companion-fixtures.mjs';

test('companion 单独要求 24 项，拒绝漏项、类型替身、私有数据和错误顺序', () => {
  checkCompanion(companion);
  assert.equal(Object.keys(companion).length, 24);
  for (const value of [undefined, null, 1, true, 'true', []]) {
    assert.throws(() => checkCompanion(value), /companion object/);
  }
  assert.throws(() => checkCompanion({ ...companion, token: 1 }), /unexpected companion data/);
  for (const [key, value] of Object.entries(companion)) {
    const bad = Array.isArray(value) ? [value.toReversed(), value.slice(1), [...value, ...value],
      value.with(1, value[0]), { ...value }, value.join(','), value.map(v => typeof v === 'number' ? String(v) : v.toUpperCase())] :
      value === true ? [false, 0, 1, 'true', {}, []] : [true, 0, 98, 100, 101, value + 1, String(value)];
    const missing = { ...companion };
    delete missing[key];
    const pattern = new RegExp('companion[.]' + key);
    assert.throws(() => checkCompanion(missing), pattern);
    for (const wrong of [null, ...bad]) assert.throws(() => checkCompanion({ ...companion, [key]: wrong }), pattern);
  }
});

test('两包逐个基础物理格验承托，末格和圆边内的透明洞也会关闭资格', () => {
  assert.throws(() => checkCompanionSupport([]), /pose.base/);
  for (const [name, indices] of [['star', [94, 95, 96, 97, 98, 99, 100, 101]], ['qingya', [6, 7]]]) {
    const poses = indices.map(physical => ({ physical, cell: sourceCell(name, physical) }));
    checkCompanionSupport(poses);
    for (const [x, y] of [[139, 182], [162, 182]]) {
      const { physical, cell } = poses.at(-1);
      const hole = copy(surface(256, 256), cell);
      copy(hole, surface(4, 4), x, y);
      assert.throws(() => checkCompanionSupport(poses.with(-1, { physical, cell: hole })),
        new RegExp('unsupported pose.base cell ' + physical));
    }
  }
});

const small = companionPictures(), retina = companionPictures(208), layered = companionPictures(208, true);

function fixture(t, pictures = small, mac = true) {
  const root = mkdtempSync(join(tmpdir(), 'petverse-companion-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'companion');
  mkdirSync(dir);
  const file = name => join(dir, name);
  for (const [name, bytes] of pictures) writeFileSync(file(name), bytes);
  const verify = () => checkCompanionImages(dir, mac);
  function reject(name, ...invalid) {
    for (const bytes of invalid) {
      writeFileSync(file(name), bytes);
      assert.throws(verify, new RegExp(name));
    }
    writeFileSync(file(name), pictures.get(name));
  }
  return { dir, root, file, verify, reject };
}

test('不按阶段写死画格，双向四态均可识别星月八格和晴芽两格', t => {
  const { file, verify } = fixture(t, small, false);
  const frames = {};
  for (let k = 0; k < 8; k++) {
    for (const [role, physical] of [['star', 94 + k], ['qingya', 6 + k % 2]]) {
      for (const left of [false, true]) {
        const plain = body(role, physical, left);
        for (const phase of ['bubble', 'invite', 'listen', 'two']) {
          const name = [role, phase, left ? 'left' : 'right'].join('-') + '.png';
          const image = { ...plain, data: Buffer.from(plain.data) };
          writeFileSync(file(name), encode(draw(image, phase, left)));
          frames[name] = physical;
        }
      }
    }
    assert.deepEqual(verify().frames, frames);
  }
});

test('分辨 104、原生 208、1x 主体配 2x 提示和完整 104→208，拒绝混用及 Windows 208', t => {
  const doubled = new Map();
  for (const name of layered.keys()) {
    const [role, phase, direction] = name.split(/[-.]/);
    const left = direction === 'left', low = alignedBody(role, role === 'star' ? 95 : 6, left);
    doubled.set(name, encode(doublePixels(draw(low, phase, left))));
  }
  for (const [pictures, pixels, sprite, cue] of [
    [small, 104, 104, 104], [retina, 208, 208, 208], [layered, 208, 104, 208], [doubled, 208, 104, 104],
  ]) {
    const { dir, file, verify } = fixture(t, pictures);
    const result = verify();
    assert.deepEqual([result.pixels, result.sprite, result.cue], [pixels, sprite, cue]);
    assert.equal(Object.keys(result.frames).length, 16);
    assert.equal(result.frames['star-invite-left.png'], 95);
    assert.equal(result.frames['qingya-bubble-right.png'], 6);
    if (pixels === 104) checkCompanionImages(dir, false);
    else assert.throws(() => checkCompanionImages(dir, false), /104pt/);
    const other = pictures === small ? retina : pictures === retina ? small : pictures === layered ? retina : layered;
    for (const [name, bytes] of other) {
      writeFileSync(file(name), bytes);
      assert.throws(verify, /consistent.*104pt|throughout companion/);
      writeFileSync(file(name), pictures.get(name));
    }
  }
});

test('104→208 逐块检查未覆盖的 RGBA，包括透明边和圆外方角', t => {
  const { reject } = fixture(t, layered);
  const name = 'star-bubble-right.png';
  for (const [x, y] of [[0, 0], [39, 30], [66, 83]]) {
    for (const offset of [0, 1, 208, 209]) {
      const image = decode(layered.get(name));
      image.data[4 * (2 * y * 208 + 2 * x + offset)] ^= 1;
      reject(name, encode(image));
    }
  }
  reject(name, encode(doublePixels(decode(small.get(name)))));
});

test('逐张拒绝 240 种互换、裸身、错动作、错误朝向和伪造透明图', t => {
  const { reject } = fixture(t, small, false);
  const hidden = surface(104, 104);
  for (let i = 0; i < hidden.data.length; i += 4) hidden.data.writeUInt32BE(0xf0dca000, i);
  for (const [name] of small) {
    for (const [key, png] of small) if (name !== key) reject(name, png);
    const [role, phase, direction] = name.split(/[-.]/), left = direction === 'left';
    const index = role === 'star' ? 94 : 6;
    const unmarked = body(role, index, left);
    reject(name, encode(unmarked), encode(hidden),
      encode(draw(body(role, role === 'star' ? 112 : 187, left), phase, left)),
      encode(draw(body(role, index, !left), phase, left)), encode(draw(unmarked, phase, !left)));
  }
});

test('只接受贴合且保持主体的提示，拒绝漂移、额外覆盖、透明洞、挖空、偏色与空白背景着墨', t => {
  const { reject } = fixture(t);
  for (const phase of ['invite', 'bubble', 'listen', 'two']) {
    const name = 'qingya-' + phase + '-right.png';
    const normal = () => decode(small.get(name));
    const shifted = draw(body('qingya', 6, false), phase, false, { dx: 2, dy: -1 });
    const hole = normal(), flat = normal(), tinted = normal();
    hole.data[4 * (75 * 104 + 57) + 3] = 254;
    for (let i = 0; i < tinted.data.length; i += 4) {
      tinted.data[i] = Math.max(0, tinted.data[i] - 12);
      if (Math.hypot(i / 4 % 104 - 57, Math.floor(i / 4 / 104) - 74) < 8) flat.data.writeUInt32BE(0xffc452ff, i);
    }
    reject(name, encode(shifted), encode(hole), encode(flat), encode(tinted));
    for (const [x, y, rgba] of [[0, 0, 1], [103, 103, 0x113355ff], [65, 82, 0xff00ffff],
      [57, 79, 0x00ff00ff], [35, 52, 0x00000000]]) {
      const wrong = normal();
      wrong.data.writeUInt32BE(rgba, 4 * (y * 104 + x));
      reject(name, encode(wrong));
    }
  }
});

test('晴芽的金色衣扣不能代替空拍或亮拍，左右均按屏幕顺序填两颗', t => {
  const { reject } = fixture(t);
  for (const left of [false, true]) {
    const suffix = left ? 'left.png' : 'right.png';
    const cue = (phase, filled) => draw(body('qingya', 6, left), phase, left, { filled });
    for (const filled of [[], [0], [1], [2], [1, 2], [0, 2], [0, 1, 2]]) {
      reject('qingya-two-' + suffix, encode(cue('two', filled)));
    }
    const plain = body('qingya', 6, left), x = left ? 47 : 57;
    for (const phase of ['listen', 'two', 'invite']) {
      const image = cue(phase, [0, 1]);
      copy(image, plain, x - 7, 71, x - 7, 71, 14, 7);
      reject('qingya-' + phase + '-' + suffix, encode(image));
    }
  }
});

test('区分泡泡高光和亮圈，拒绝断圈、实心、仅变色、无高光与单粒点', t => {
  const { reject } = fixture(t);
  for (const phase of ['bubble', 'listen', 'invite']) {
    const name = 'star-' + phase + '-right.png';
    const image = decode(small.get(name)), plain = body('star', phase === 'bubble' ? 94 : phase === 'listen' ? 98 : 95, false);
    const mono = decode(small.get(name));
    for (let y = 65; y < 85; y++) for (let x = 47; x < 67; x++) {
      const i = 4 * (104 * y + x);
      if (Math.hypot(x + 0.5 - 57.2, y + 0.5 - 74.88) < 10) {
        mono.data.fill(mono.data[i], i, i + 3);
      }
    }
    reject(name, encode(mono));
    if (phase === 'invite') {
      copy(image, plain, 48, 71, 48, 71, 6, 8);
      copy(image, plain, 60, 71, 60, 71, 6, 8);
    } else copy(image, plain, 54, 65, 54, 65, 7, 5);
    reject(name, encode(image));
    if (phase === 'bubble') {
      const glint = decode(small.get(name));
      copy(glint, plain, 52, 70, 52, 70, 5, 4);
      reject(name, encode(glint));
    }
  }
});

test('只收十六张完整有界 RGBA8，拒绝链接、目录、错尺寸、缺失、额外、CRC 和截断', t => {
  const { dir, root, file, verify, reject } = fixture(t);
  const first = 'star-bubble-right.png';
  for (const [name, bytes] of small) {
    unlinkSync(file(name));
    assert.throws(verify, new RegExp(name));
    mkdirSync(file(name));
    assert.throws(verify, /regular file/);
    rmSync(file(name), { recursive: true });
    const bad = Buffer.from(bytes);
    bad[bad.length - 1] ^= 1;
    reject(name, Buffer.alloc(0), bytes.subarray(0, 33), bad);
  }
  for (const [width, height] of [[96, 96], [104, 103], [105, 105], [312, 312]]) {
    reject(first, encode(surface(width, height)));
  }
  reject(first, Buffer.alloc(8 * 1024 * 1024 + 1));
  writeFileSync(file('extra.png'), small.get(first));
  assert.throws(verify, /unexpected companion files/);
  unlinkSync(file('extra.png'));
  if (process.platform !== 'win32') {
    const saved = join(root, 'copy.png');
    renameSync(file(first), saved);
    symlinkSync(saved, file(first));
    assert.throws(verify, /regular file/);
    unlinkSync(file(first));
    renameSync(saved, file(first));
  }
  renameSync(dir, join(root, 'evidence'));
  symlinkSync(join(root, 'evidence'), dir, 'junction');
  assert.throws(verify, /companion directory/);
});
