import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { decode, encode, surface } from '../../assets/tools/png.mjs';
import { checkChain, checkChainImages } from '../check-native-report.mjs';
import { chain, chainPictures, paint, shapes } from './chain-fixtures.mjs';
import { raster, sourceCell } from './cell-fixtures.mjs';

test('chain 恰有版本、102 码、双角色双尺寸与 13 项原生布尔断言', () => {
  checkChain(chain);
  assert.equal(Object.keys(chain).length, 17);
  for (const invalid of [undefined, null, true, 1, 'true', []]) {
    assert.throws(() => checkChain(invalid), /chain object/);
  }
  assert.throws(() => checkChain({ ...chain, ticket: 1 }), /unexpected chain data/);
  for (const [key, value] of Object.entries(chain)) {
    const invalid = Array.isArray(value) ?
      [value.toReversed(), value.slice(1), value.concat(value), { ...value }, value.with(1, value[0]),
        value.join(','), value.map(v => typeof v === 'string' ? v.toUpperCase() : String(v))] :
      value === true ? [false, 0, 1, 'true', [], {}] : [true, 0, 98, 99, 100, 101, value + 1, String(value)];
    const partial = { ...chain };
    delete partial[key];
    const error = new RegExp('chain\\.' + key);
    assert.throws(() => checkChain(partial), error);
    for (const bad of [null, ...invalid]) assert.throws(() => checkChain({ ...chain, [key]: bad }), error);
  }
});

const small = chainPictures(), retina = chainPictures(208);
function fixture(t, pictures = small) {
  const root = mkdtempSync(join(tmpdir(), 'petverse-chain-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'chain');
  mkdirSync(dir);
  const file = name => join(dir, name);
  for (const [name, data] of pictures) writeFileSync(file(name), data);
  const verify = () => checkChainImages(dir);
  function reject(name, ...changes) {
    for (const bytes of changes) {
      writeFileSync(file(name), bytes);
      assert.throws(verify, new RegExp(name));
    }
    writeFileSync(file(name), pictures.get(name));
  }
  return { root, dir, file, reject, verify };
}

test('正向 104 点透明图仅 macOS 可整套用 2x，允许另一基础格，拒绝混合、裁切和错比例', t => {
  for (const [pictures, side] of [[small, 104], [retina, 208]]) {
    const { dir, reject, file, verify } = fixture(t, pictures);
    verify();
    if (side === 104) checkChainImages(dir, false);
    else assert.throws(() => checkChainImages(dir, false), /104pt/);
    const alt = side === 104 ? retina : small;
    for (const [name, bytes] of alt) {
      // If the first image is replaced, it is the second that establishes
      // the mismatch. Neither input has a preferred backing scale on macOS.
      writeFileSync(file(name), bytes);
      assert.throws(verify, /consistent.*104pt/);
      writeFileSync(file(name), pictures.get(name));
    }
    for (const shape of shapes) {
      const [name] = shape;
      const altPose = sourceCell(name, name.startsWith('star') ? 95 : 7);
      writeFileSync(file(name + '-hint.png'), encode(paint(raster(altPose, side), shape)));
    }
    verify();
  }
  const { reject } = fixture(t);
  for (const [w, h] of [[96, 96], [105, 105], [104, 103], [256, 256], [312, 312]]) {
    reject('star-pair-hint.png', encode(surface(w, h)));
  }
});

test('每张证据必须来自对应角色、阶段与原画，改名、镜像、重复、藏色和角上多点都无效', t => {
  const { reject } = fixture(t);
  for (const [name, png] of small) {
    for (const [other, data] of small) if (name !== other) reject(name, data);
    const body = decode(png);
    const mirror = surface(104, 104);
    for (let i = 0; i < 104 ** 2; ++i) {
      mirror.data.writeUInt32BE(body.data.readUInt32BE(i * 4), (i + 103 - 2 * (i % 104)) * 4);
    }
    const hidden = surface(104, 104);
    for (let i = 0; i < body.data.length; i += 4) hidden.data.writeUInt32BE(0xffff9900, i);
    body.data.writeUInt32BE(0x7587ffff, 0);
    reject(name, encode(mirror), encode(hidden), encode(body));
  }
});

test('提示必须贴合原画锚点，拒绝无标、任意同位错标、单色、挖空、偏移与超出 20 点的墨迹', t => {
  const { reject } = fixture(t);
  for (const shape of shapes) {
    const [name, base, , u, v, mark] = shape, hint = name + '-hint.png';
    const normal = () => raster(sourceCell(name, base), 104);
    reject(hint, encode(normal()), encode(paint(normal(), shape, 4)));
    for (const other of shapes) {
      if (other[5] !== mark) reject(hint, encode(paint(normal(), shape.with(5, other[5]))));
    }
    const offset = (x, y) => (Math.floor(v * 104 / 256 + y) * 104 + Math.floor(u * 104 / 256 + x)) * 4;
    const hole = paint(normal(), shape), outside = paint(normal(), shape), flat = normal();
    hole.data.writeUInt32BE(0xffffff00, offset(0, 0));
    outside.data.writeUInt32BE(0x00ff00ff, offset(11, 0));
    for (let y = -6; y <= 6; ++y) {
      for (let x = -6; x <= 6; ++x) flat.data.writeUInt32BE(0x888888ff, offset(x, y));
    }
    reject(hint, encode(hole), encode(outside), encode(flat));
  }
});

test('收尾须是各自减弱代表格，拒绝相近开场、普通坐姿、叠回提示及整体偏色', t => {
  const { reject } = fixture(t);
  for (const shape of shapes) {
    const [name, base, end] = shape;
    const frame = raster(sourceCell(name, end), 104);
    const tinted = decode(small.get(name + '-end.png'));
    for (let i = 0; i < tinted.data.length; i += 4) {
      tinted.data[i] = Math.max(0, tinted.data[i] - 24);
    }
    reject(name + '-end.png', encode(raster(sourceCell(name, base), 104)), encode(paint(frame, shape)),
      encode(tinted), encode(raster(sourceCell(name, name.startsWith('star') ? 112 : 203), 104)));
  }
});

test('证据目录只收八张有界普通 PNG，逐张查缺图、文件类型、解码与 CRC', t => {
  const { dir, file, verify, reject } = fixture(t);
  assert.equal(small.size, 8);
  for (const [name, png] of small) {
    unlinkSync(file(name));
    assert.throws(verify, new RegExp(name));
    mkdirSync(file(name));
    assert.throws(verify, /regular file/);
    rmSync(file(name), { recursive: true });
    const corrupted = Buffer.from(png);
    corrupted[corrupted.length - 1] ^= 1;
    reject(name, Buffer.alloc(0), png.subarray(0, 33), corrupted, Buffer.alloc(8 * 1024 * 1024 + 1));
  }
  mkdirSync(join(dir, 'extra'));
  assert.throws(verify, /unexpected chain files/);
});

test('拒绝以目录链接或图像链接替换实绘', t => {
  const { dir, root, file, verify } = fixture(t);
  const name = 'star-pair-end.png';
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
  const other = join(root, 'other');
  renameSync(dir, other);
  symlinkSync(other, dir, 'junction');
  assert.throws(verify, /chain directory/);
});
