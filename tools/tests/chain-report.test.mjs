import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { copy, decode, encode, surface } from '../../assets/tools/png.mjs';
import { checkChain, checkChainImages } from '../check-native-report.mjs';
import { chain, chainPictures, paint, raster, shapes, sourceCell } from './chain-fixtures.mjs';

test('chain 恰有版本、100 码、双角色双尺寸与 13 项原生布尔断言', () => {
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
      value === true ? [false, 0, 1, 'true', [], {}] : [true, 0, 98, 99, value + 1, String(value)];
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

function doublePixels(image) {
  const out = surface(208, 208);
  for (let y = 0; y < 208; y++) {
    for (let x = 0; x < 208; x++) {
      const src = 4 * (Math.floor(y / 2) * 104 + Math.floor(x / 2));
      out.data.writeUInt32BE(image.data.readUInt32BE(src), 4 * (y * 208 + x));
    }
  }
  return out;
}

test('macOS 1x 主体与独立 2x 提示合成时仍逐像素验图，八图不能混用主体倍率', t => {
  const pictures = new Map();
  for (const shape of shapes) {
    const [name, base, end] = shape;
    for (const [phase, index] of [['hint', base], ['end', end]]) {
      // Approximate the center-aligned 104px footprint (257.48 source
      // pixels) with one pixel of padding and independent subpixel sampling.
      const padded = copy(surface(258, 258), sourceCell(name, index), 1, 1);
      const image = doublePixels(raster(padded, 104));
      if (phase === 'hint') paint(image, shape);
      pictures.set(name + '-' + phase + '.png', encode(image));
    }
  }
  const { dir, file, reject, verify } = fixture(t, pictures);
  verify();
  assert.throws(() => checkChainImages(dir, false), /104pt/);
  const end = 'star-pair-end.png', hint = 'star-pair-hint.png';
  writeFileSync(file(end), retina.get(end));
  assert.throws(verify, /star-pair-end.png.*sprite=208px expected 104px/);
  writeFileSync(file(end), pictures.get(end));
  const stray = decode(pictures.get(end));
  stray.data.writeUInt32BE(0xff8844ff, 0);
  reject(end, encode(stray), pictures.get('star-repeat-end.png'), encode(doublePixels(decode(small.get(end)))));
  reject(hint, pictures.get('star-repeat-hint.png'), pictures.get(end));
  // Keep the entire block uniform so this exercises the 1x reference itself.
  for (const alpha of [16, 17]) {
    for (const pixel of [0, 1, 208, 209]) stray.data.writeUInt32BE(alpha, 4 * pixel);
    writeFileSync(file(end), encode(stray));
    if (alpha === 16) verify();
    else assert.throws(verify, /sprite=104px output=208px.*background alpha=17 expected <=16 pixel=\(0,0\)/);
  }
});

test('报错指出格内像素或锚点和原有门槛，不暴露目录，也不串用候选姿势', t => {
  const { root, file, verify } = fixture(t);
  const end = 'star-pair-end.png', hint = 'star-pair-hint.png';
  function check(name, image, expected) {
    writeFileSync(file(name), encode(image));
    if (expected) {
      assert.throws(verify, error => error.message.startsWith(name) && !error.message.includes(root) &&
        expected.test(error.message));
    } else verify();
    writeFileSync(file(name), small.get(name));
  }
  const frame = decode(small.get(end));
  for (const [i, limit, error] of [
    [3, 16, /background alpha=17 expected <=16 pixel=\(0,0\)px/],
    [4 * (52 * 104 + 52) + 3, 199, /body max delta=57 expected <=56 pixel=\(52,52\)px/],
  ]) {
    const original = frame.data[i];
    frame.data[i] = limit;
    check(end, frame);
    frame.data[i] += Math.sign(limit - original);
    check(end, frame, error);
    frame.data[i] = original;
  }
  const body = raster(sourceCell('star', 94), 104);
  check(hint, body, /candidate=1\/8 ink=0 expected 32\.\.300pt² anchor=\(38\.594,90\.594\)pt/);
  check(hint, raster(sourceCell('star', 95), 104), /candidate=2\/8 ink=0/);
  check(hint, paint(body, shapes[0].with(5, 'star')), /localized feather.*tilt=.*expected <-3/);
  body.data[4 * (90 * 104 + 38) + 3] = 0;
  check(hint, body, /overlay alpha loss=255 expected <=56 pixel=\(38,90\)px/);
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
  assert.throws(() => checkChainImages(join(root, 'missing')), /^Error: chain directory: ENOENT$/);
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
