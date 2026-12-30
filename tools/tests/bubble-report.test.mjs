import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { copy, decode, encode, surface } from '../../assets/tools/png.mjs';
import { checkBubble, checkBubbleImages } from '../check-native-report.mjs';
import { beats, bubble, bubblePictures } from './bubble-fixtures.mjs';
import { doublePixels, raster, sourceCell } from './cell-fixtures.mjs';

test('bubble 严格限于 18 项，拒绝旧事件数、缺值、类型替身、乱序、重复和外带数据', () => {
  checkBubble(bubble);
  assert.equal(Object.keys(bubble).length, 18);
  for (const invalid of [null, undefined, true, 'true', [], 1]) assert.throws(() => checkBubble(invalid), /bubble object/);
  assert.throws(() => checkBubble({ ...bubble, round: 7 }), /unexpected bubble data/);
  for (const [key, value] of Object.entries(bubble)) {
    const errors = Array.isArray(value) ?
      [value.toReversed(), value.slice(1), [...value, ...value], value.with(1, value[0]), { ...value }, value.join(','),
        value.map(v => typeof v === 'number' ? String(v) : v.toUpperCase())] :
      value === true ? [false, 0, 1, 'true', {}, []] : [true, 0, 98, 99, 100, 101, value + 1, String(value)];
    const partial = { ...bubble };
    delete partial[key];
    const pattern = new RegExp('bubble[.]' + key);
    assert.throws(() => checkBubble(partial), pattern);
    for (const bad of [null, ...errors]) assert.throws(() => checkBubble({ ...bubble, [key]: bad }), pattern);
  }
});

const small = bubblePictures(), retina = bubblePictures(208);
function fixture(t, pictures = small) {
  const root = mkdtempSync(join(tmpdir(), 'petverse-bubble-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'bubble');
  mkdirSync(dir);
  const file = name => join(dir, name);
  for (const [name, png] of pictures) writeFileSync(file(name), png);
  const verify = () => checkBubbleImages(dir);
  function reject(name, ...replacements) {
    for (const data of replacements) {
      writeFileSync(file(name), data);
      assert.throws(verify, new RegExp(name));
    }
    writeFileSync(file(name), pictures.get(name));
  }
  return { root, dir, file, verify, reject };
}

test('只收整套 104 点普通动作，Windows 拒绝 208 像素，macOS 拒绝混搭比例', t => {
  for (const pictures of [small, retina]) {
    const { dir, file, verify } = fixture(t, pictures);
    verify();
    if (pictures === small) checkBubbleImages(dir, false);
    else assert.throws(() => checkBubbleImages(dir, false), /104pt/);
    for (const [name, png] of pictures === small ? retina : small) {
      writeFileSync(file(name), png);
      assert.throws(verify, /consistent.*104pt/);
      writeFileSync(file(name), pictures.get(name));
    }
  }
  const { reject } = fixture(t);
  for (const [w, h] of [[96, 96], [104, 103], [105, 105], [312, 312]]) {
    reject(beats[0][0], encode(surface(w, h)));
  }
});

// Approximate the center-aligned 104px sprite independently of the gate.
// The host repeats its samples without interpolation on the 208px canvas.
function sprite(name, cell, mirror = false) {
  const padded = copy(surface(258, 258), sourceCell(name, cell), 1, 1);
  return raster(padded, 104, mirror);
}
const enlarged = new Map(beats.map(([name, cell]) => [name, encode(doublePixels(sprite(name, cell)))]));

test('macOS 只收整套同源倍率的泡泡图，原生 208 和 104→208 不得混用', t => {
  const { dir, verify, file, reject } = fixture(t, enlarged);
  verify();
  assert.throws(() => checkBubbleImages(dir, false), /104pt/);
  for (const [name, cell, other] of beats) {
    writeFileSync(file(name), retina.get(name));
    assert.throws(verify, /sprite=.* expected .* throughout bubble/);
    writeFileSync(file(name), enlarged.get(name));
    reject(name, encode(doublePixels(decode(small.get(name)))), encode(doublePixels(sprite(name, other))),
      encode(doublePixels(sprite(name, cell, true))), encode(surface(208, 208)));
  }
  const last = beats.at(-1)[0];
  unlinkSync(file(last));
  assert.throws(verify, /qingya-pop-2.png: missing bubble image/);
});

test('整格 2×2 逐样本相同才能还原 104，禁止借用接龙提示豁免或只取左上角', t => {
  const { reject } = fixture(t, enlarged);
  for (const [name, x, y] of [['star-lift-1.png', 38, 90], ['qingya-pop-2.png', 103, 103]]) {
    const bytes = enlarged.get(name);
    for (const offset of [0, 1, 208, 209]) {
      // Include hidden RGB in the final transparent block as well as
      // visible pixels inside the bounds of a chain marker.
      for (const channel of [0, 3]) {
        const image = decode(bytes);
        image.data[4 * (2 * y * 208 + 2 * x + offset) + channel] ^= 1;
        reject(name, encode(image));
      }
    }
  }
});

test('整块一致仍须在 104 原尺寸核对局部色差、透明区、漏画和整体误差', t => {
  const { file, reject, verify } = fixture(t, enlarged);
  const name = 'star-lift-1.png';
  const image = sprite(name, 255), i = 4 * (30 * 104 + 39);
  assert.deepEqual([...image.data.subarray(i, i + 4)], [99, 72, 155, 255]);
  const enlargedPNG = () => encode(doublePixels(image));
  image.data[i] += 56;
  writeFileSync(file(name), enlargedPNG());
  verify();
  image.data[i]++;
  reject(name, enlargedPNG());
  for (const rgba of [[160, 73, 157, 215], [29, 73, 157, 215], [0, 0, 0, 0]]) {
    image.data.set(rgba, i);
    reject(name, enlargedPNG());
  }
  image.data.set([99, 72, 155, 255], i);
  for (const a of [1, 7, 16, 21, 24, 255]) {
    image.data.writeUInt32BE(0x835ae500 + a, 0);
    reject(name, enlargedPNG());
  }
  image.data.writeUInt32BE(0, 0);
  for (let j = 0; j < image.data.length; j += 4) image.data[j] = Math.max(0, image.data[j] - 20);
  reject(name, enlargedPNG());
});

test('104 源格的淡边与系统实测吻合，同一处整块错色和过量覆盖仍被拒', t => {
  const { file, reject, verify } = fixture(t, enlarged);
  const name = 'qingya-pop-2.png', image = sprite(name, 218);
  const i = 4 * (13 * 104 + 65);
  // Captured in memory with Core Graphics from the shipped 256px cell.
  for (const [k, alpha] of [4, 9, 8].entries()) image.data.writeUInt32BE(alpha, i + 4 * k);
  writeFileSync(file(name), encode(doublePixels(image)));
  verify();
  for (const pixel of [0xff000009, 0x00ff0009, 0x0000ff09, 0x00000010, 0x00000019]) {
    image.data.writeUInt32BE(pixel, i + 4);
    reject(name, encode(doublePixels(image)));
  }
});

test('逐拍拒绝 56 种互换、原格直出、错姿势、反向、隐色、整体偏色和透明底污染', t => {
  const { reject } = fixture(t);
  const hidden = surface(104, 104);
  for (let i = 0; i < hidden.data.length; i += 4) hidden.data.writeUInt32BE(0xf0deaa00, i);
  for (const [name, index, other] of beats) {
    for (const [key, png] of small) if (name !== key) reject(name, png);
    const source = sourceCell(name, index);
    const tinted = decode(small.get(name));
    for (let i = 0; i < tinted.data.length; i += 4) tinted.data[i] = Math.max(0, tinted.data[i] - 24);
    reject(name, encode(source), encode(raster(sourceCell(name, other), 104)), encode(raster(source, 104, true)),
      encode(hidden), encode(tinted));
    const image = decode(small.get(name));
    for (const alpha of [1, 7, 16, 21, 24, 255]) {
      image.data.writeUInt32BE(0x835ae500 + alpha, 0);
      reject(name, encode(image));
    }
  }
});

test('允许 2x 星月第二拍实际缩放的相邻浅边，拒绝同处错色和过量覆盖', t => {
  const { file, reject, verify } = fixture(t, retina);
  const name = 'star-lift-2.png', image = decode(retina.get(name));
  const offset = 4 * (72 * 208 + 168);
  assert.equal(image.data[offset + 3], 0);
  image.data.writeUInt32BE(0xffce7915, offset);
  writeFileSync(file(name), encode(image));
  verify();
  for (const pixel of [0x00ff0004, 0x00000007, 0x00ff0015, 0x00000015, 0xffce7919, 0xffce7950, 0x7979eeff]) {
    image.data.writeUInt32BE(pixel, offset);
    reject(name, encode(image));
  }
});

test('在黑底或白底单独超限的局部错色，都不能靠全图平均误差过关', t => {
  const { reject } = fixture(t);
  const name = 'star-lift-1.png', image = decode(small.get(name));
  const offset = 4 * (20 * 104 + 55);
  assert.deepEqual([...image.data.subarray(offset, offset + 4)], [96, 68, 140, 255]);
  // Alpha drops by 40. Red moves from 96 to 132 (172 on white)
  // or to 24 (64 on white), crossing the local bound only on one background.
  for (const red of [157, 28]) {
    image.data.set([red, 68, 140, 215], offset);
    reject(name, encode(image));
  }
});

test('证据恰有八个普通文件，拒绝空、缺、截断、CRC 错、过大、多余或链接', t => {
  const { root, dir, file, verify, reject } = fixture(t);
  assert.equal(small.size, 8);
  for (const [name, png] of small) {
    unlinkSync(file(name));
    assert.throws(verify, new RegExp(name));
    mkdirSync(file(name));
    assert.throws(verify, /regular file/);
    rmSync(file(name), { recursive: true });
    const corrupted = Buffer.from(png);
    corrupted[corrupted.length - 1] ^= 1;
    reject(name, Buffer.alloc(0), png.subarray(0, 33), corrupted);
  }
  const name = beats[0][0];
  reject(name, Buffer.alloc(8 * 1024 * 1024 + 1));
  writeFileSync(file('extra.png'), small.get(name));
  assert.throws(verify, /unexpected bubble files/);
  unlinkSync(file('extra.png'));
  const backup = join(root, 'saved.png');
  renameSync(file(name), backup);
  try {
    symlinkSync(backup, file(name), 'file');
    assert.throws(verify, /regular file/);
    unlinkSync(file(name));
  } catch (error) {
    if (process.platform !== 'win32' || error.code !== 'EPERM') throw error;
  }
  renameSync(backup, file(name));
  const saved = join(root, 'saved');
  renameSync(dir, saved);
  symlinkSync(saved, dir, 'junction');
  assert.throws(verify, /bubble directory/);
});
