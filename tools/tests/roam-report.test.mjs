import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { decode, encode, surface, tile } from '../../assets/tools/png.mjs';
import { checkRoam, checkRoamImages } from '../check-native-report.mjs';
import { pictures, roam, scaleCell, sourceCells } from './roam-fixtures.mjs';

const cells = sourceCells();
const originals = pictures(cells);

function folder(t) {
  const root = mkdtempSync(join(tmpdir(), 'petverse-roam-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'roam');
  mkdirSync(dir);
  for (const [name, bytes] of originals) writeFileSync(join(dir, name), bytes);
  return dir;
}

test('roam 的字段、类型、顺序与十个回放结论均须精确', () => {
  checkRoam(roam);
  for (const wrong of [undefined, null, 1, [], true, 'true']) assert.throws(() => checkRoam(wrong), /roam object/);
  assert.throws(() => checkRoam({ ...roam, bounds: [] }), /unexpected roam data/);
  for (const [key, value] of Object.entries(roam)) {
    const bad = Array.isArray(value) ?
      [value.toReversed(), value.slice(1), [...value, value[0]], value.with(0, value[1]), value.join(','), { ...value },
        value.map(v => typeof v === 'string' ? v.toUpperCase() : String(v))] :
      value === true ? [false, 0, 1, 'true', [], {}] : [0, true, 82, 89, String(value)];
    for (const wrong of [undefined, null, ...bad]) {
      assert.throws(() => checkRoam({ ...roam, [key]: wrong }), new RegExp('roam\\.' + key));
    }
  }
});

test('双包四种实绘按图集和动作分别匹配，兼容镜像、两档尺寸及高分屏', t => {
  const dir = folder(t);
  checkRoamImages(dir);
  for (const size of [96, 104, 144, 192, 208, 312]) {
    for (const [name, bytes] of pictures(cells, size, true)) writeFileSync(join(dir, name), bytes);
    checkRoamImages(dir);
  }
});

test('漫游图拒绝缺图、截断、CRC 错、透明、纯色、裁切、过小和过量文件', t => {
  const dir = folder(t);
  const check = () => checkRoamImages(dir);
  const blank = surface(96, 96), clear = encode(blank);
  blank.data.fill(255);
  const flat = encode(blank);
  for (const [name, data] of originals) {
    const file = join(dir, name), pattern = new RegExp(name);
    unlinkSync(file);
    assert.throws(check, pattern);
    mkdirSync(file);
    assert.throws(check, /regular roam image/);
    rmSync(file, { recursive: true });
    const crc = Buffer.from(data);
    crc[crc.length - 1] ^= 1;
    const clipped = scaleCell(cells.get(name), 96);
    clipped.data.fill(0, 0, clipped.data.length / 2);
    for (const bad of [Buffer.alloc(0), data.subarray(0, 33), crc, clear, flat, encode(clipped),
      encode(surface(96, 104)), encode(scaleCell(cells.get(name), 95))]) {
      writeFileSync(file, bad);
      assert.throws(check, pattern);
    }
    writeFileSync(file, data);
  }
  writeFileSync(join(dir, 'extra.json'), '{}');
  assert.throws(check, /unexpected roam files/);
  unlinkSync(join(dir, 'extra.json'));
  writeFileSync(join(dir, 'star-rise.png'), Buffer.alloc(8 * 1024 * 1024 + 1));
  assert.throws(check, /oversized roam image/);
});

test('换包、错阶段、放大改码或改透明处 RGB 不能冒充另一张漫游图', t => {
  const dir = folder(t);
  for (const [name, original] of originals) {
    const file = join(dir, name);
    for (const [other, bytes] of originals) {
      if (name === other) continue;
      writeFileSync(file, bytes);
      assert.throws(() => checkRoamImages(dir), new RegExp(name));
    }
    writeFileSync(file, original);
  }
  const copy = scaleCell(cells.get('qingya-hang.png'), 192);
  for (let i = 0; i < copy.data.length; i += 4) {
    if (!copy.data[i + 3]) copy.data.writeUInt32BE(0x98223300, i);
  }
  copy.data.writeUInt32BE(0xff2233ff, 4 * (100 * 192 + 96));
  writeFileSync(join(dir, 'qingya-climb.png'), encode(copy, { filtered: true }));
  assert.throws(() => checkRoamImages(dir), /qingya-climb/);
});

test('与原地活动轮廓相近的其他实格仍须拒绝', t => {
  const dir = folder(t);
  for (const [name, pack, similar] of [
    ['star-rest.png', 'starmoon', [95, 96, 98, 99, 100, 101, 110, 117, 134, 135, 136, 144]],
    ['qingya-rest.png', 'qingya', [5, 82]],
  ]) {
    const atlas = decode(readFileSync(join(import.meta.dirname, '../../assets', pack, 'atlas.png')));
    for (const index of similar) {
      const source = tile(atlas, index);
      writeFileSync(join(dir, name), encode(scaleCell(source, 104, true)));
      assert.throws(() => checkRoamImages(dir), new RegExp(name));
    }
    writeFileSync(join(dir, name), originals.get(name));
  }
});

test('漫游图和目录不能用指向其它位置的链接替代', t => {
  const dir = folder(t), saved = join(dir, '..', 'saved');
  if (process.platform !== 'win32') {
    const file = join(dir, 'star-rise.png');
    renameSync(file, saved);
    symlinkSync(saved, file);
    assert.throws(() => checkRoamImages(dir), /regular roam image/);
    unlinkSync(file);
    renameSync(saved, file);
  }
  renameSync(dir, saved);
  symlinkSync(saved, dir, 'junction');
  assert.throws(() => checkRoamImages(dir), /roam directory/);
});
