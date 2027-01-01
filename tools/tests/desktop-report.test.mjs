import assert from 'node:assert/strict';
import { linkSync, mkdirSync, mkdtempSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { encode, surface } from '../../assets/tools/png.mjs';
import { checkDesktop, checkDesktopImages } from '../check-native-report.mjs';
import { checkDesktopReplay } from '../desktop-report.mjs';
import { desktop, desktopPicture, desktopPictures } from './desktop-fixtures.mjs';

const native = data => checkDesktop(data, true);
function reject(key, ...values) {
  for (const value of values) assert.throws(() => native({ ...desktop, [key]: value }), new RegExp('desktop\\.' + key));
}

test('Desktop v1 独立要求全部字段、精确类型和顺序，错误不回显原始数据', () => {
  native(desktop);
  for (const value of [null, [], 'true', 1]) assert.throws(() => native(value), /desktop object/);
  for (const [key, value] of Object.entries(desktop)) {
    const copy = { ...desktop };
    delete copy[key];
    assert.throws(() => native(copy), new RegExp('desktop\\.' + key));
    reject(key, false, null, typeof value === 'string' ? value + ' ' : String(value),
      typeof value === 'boolean' ? 1 : true);
  }
  assert.throws(() => native(Object.create(desktop)), /unexpected desktop data/);
  assert.throws(() => native({ ...desktop, token: 9 }), /unexpected desktop data/);
  assert.throws(() => native({ ...desktop, input: 'DUMMY-PRIVATE' }),
    error => /desktop\.input/.test(error.message) && !error.message.includes('DUMMY-PRIVATE'));
  reject('api', 2);
  reject('events', 98, 101, 103);
  reject('packs', desktop.packs.toReversed(), ['starmoon', 'starmoon']);
  reject('sizes', [96], [104, 96], [96, 104, 112]);
});

test('普通安全空地不能冒充打字或精确输入，Wine 仅能单验回放', () => {
  checkDesktop({ ...desktop, runtime: 'windows' }, false);
  const wine = { ...desktop, runtime: 'wine' };
  assert.equal(checkDesktopReplay(wine, false), 'wine');
  assert.throws(() => checkDesktop(wine, false), /native host/);
  assert.throws(() => checkDesktopReplay({ ...wine, hidden: false }, false), /desktop\.hidden/);
  assert.throws(() => checkDesktop(desktop, false), /desktop\.runtime/);
  reject('runtime', 'windows', 'wine', 'mac');
  reject('input', 'typing', 'real', 'fixture');
  reject('precision', 'exact', 'typing', 'clear');
  reject('exact_frames', -1, 1);
});

test('逐格篡改到期、恢复、对话换票、出行结算和授权序列均被拦截', () => {
  for (const key of ['safety', 'dialog', 'trip', 'memory']) {
    const rows = desktop[key];
    reject(key, rows.slice(1), [...rows, rows.at(-1)], rows.toReversed(), rows.flat());
    for (const [index, row] of rows.entries()) {
      reject(key, rows.with(index, []), rows.with(index, [...row, 0]));
      for (const [col, value] of row.entries()) {
        const changed = typeof value === 'boolean' ? !value : value + 1;
        reject(key, rows.with(index, row.with(col, changed)), rows.with(index, row.with(col, String(value))));
      }
    }
  }
  reject('safety', desktop.safety.with(1, [100, 400, true]), desktop.safety.with(2, [101, 0, true]));
  reject('dialog', desktop.dialog.with(1, [8, 1, 0]), desktop.dialog.with(2, [8, 1, 2]));
  reject('stale', 0, -6);
  for (let scene = 3; scene <= 7; ++scene) native({ ...desktop, daily: [scene, scene] });
  reject('daily', [], [4], [4, 3, 5], [2, 3], [4, 8], [4, '4'], [4, 4.5], [4, null]);
});

test('仅指定收藏加一，同版重开不补发，拒绝未结算、重复、错类及越界礼物', () => {
  for (const gift of [1, 2, 3]) {
    const settled = [false, 0, 0, 0].with(gift, 1);
    const trip = [...desktop.trip.slice(0, 2), settled, settled];
    native({ ...desktop, gift, trip });
    for (const row of [settled.with(0, true), settled.with(gift, 2), settled.with(gift % 3 + 1, 1)]) {
      assert.throws(() => native({ ...desktop, gift, trip: trip.with(3, row) }), /desktop\.trip/);
    }
  }
  reject('gift', 0, 1.5, 4, '2');
  reject('trip', [[false, 0, 0, 0], [true, 0, 0, 0], [false, 1, 0, 0], [false, 1, 0, 0]]);
});

test('记忆须分步授权，展示与纠正不增加观察，撤权同清，两种偏好可更正', () => {
  for (const [calm, play, correction] of [[0, 1, 1], [20, 20, 2], [1, 0, 1]]) {
    const corrected = [63, calm, play, correction];
    native({ ...desktop, memory: [[15, 0, 0, 0], [31, calm, play, 0], corrected, corrected, [15, 0, 0, 0]] });
  }
  for (const [calm, play, correction] of [[0, 0, 2], [-1, 2, 2], [1, 21, 2], [0.5, 1, 2], [1, 0, 0], [1, 0, 3]]) {
    const corrected = [63, calm, play, correction];
    reject('memory', [[15, 0, 0, 0], [31, calm, play, 0], corrected, corrected, [15, 0, 0, 0]]);
  }
  const { memory } = desktop;
  reject('memory', memory.with(1, [63, 1, 0, 0]), memory.with(3, [63, 1, 0, 0]),
    memory.with(4, [31, 0, 0, 0]), memory.with(4, [15, 1, 0, 2]), memory.with(4, [47, 0, 0, 0]));
});

function fixture(t, scale = 2) {
  const root = mkdtempSync(join(tmpdir(), 'desktop-test-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'desktop');
  mkdirSync(dir);
  const files = desktopPictures(scale);
  function write(name, bytes = files.get(name)) { writeFileSync(join(dir, name), bytes); }
  for (const [name] of files) write(name);
  const check = () => checkDesktopImages(dir);
  check();
  return { check, dir, root, files, write };
}

test('四张离屏问答与布局文件须齐备，允许跨包同文和不同 DPI', t => {
  for (const scale of [1, 1.5, 4]) fixture(t, scale);
  const { dir, files, check, write } = fixture(t);
  for (const [name] of files) {
    unlinkSync(join(dir, name));
    assert.throws(check, /missing desktop evidence/);
    write(name);
  }
  write('extra.txt', 'synthetic');
  assert.throws(check, /unexpected desktop files/);
});

test('拒绝损坏、空白、透明角异常、超限或仅透明区变化的问答图', t => {
  const { check, write, files } = fixture(t);
  const ask = 'star-ask.png', reply = 'star-reply.png';
  const bad = Buffer.from(files.get(ask));
  bad[bad.length - 1] ^= 1;
  const opaqueCorner = desktopPicture(true);
  opaqueCorner.data[3] = 255;
  const flat = desktopPicture(true);
  for (let i = 3; i < flat.data.length; i += 4) {
    if (flat.data[i]) flat.data.writeUInt32BE(0xffffffff, i - 3);
  }
  for (const data of [bad, Buffer.alloc(0), Buffer.alloc(8 * 1024 * 1024 + 1), encode(opaqueCorner), encode(flat),
    ...[[95, 64], [100, 63], [96, 97], [600, 110], [2049, 512], [1600, 1537]].map(([w, h]) => encode(surface(w, h)))]) {
    write(ask, data);
    assert.throws(check, /star-ask/);
  }
  write(ask);
  const copy = desktopPicture(true);
  copy.data[0] ^= 255;
  write(reply, encode(copy));
  assert.throws(check, /too similar/);
  write(reply);
  write(ask, files.get(reply));
  assert.throws(check, /accept missing visible content/);
});

test('布局必须与像素、关闭键和选项对应，不得重叠越界或夹带数据', t => {
  const { check, write, files } = fixture(t);
  const file = 'layout.json', layout = JSON.parse(files.get(file));
  for (const data of [Buffer.alloc(65537), Buffer.from([0xff]), '{', 'null', '{}']) {
    write(file, data);
    assert.throws(check, /layout/);
  }
  for (const mutate of [
    l => { l.raw = 123; }, l => { l.lines.extra = {}; }, l => { delete l.lines['qingya-reply']; },
    l => { l.scale = '2'; }, l => { l.scale = 0.5; }, l => { l.scale = 5; }, l => { l.scale = 1; },
    (l, a) => { a.width++; }, (l, a) => { a.height = '120'; }, (l, a) => { delete a.later; },
    (l, a) => { l.lines['star-reply'].accept = a.accept; }, (l, a) => { a.accept = a.later; },
    (l, a) => { [a.later, a.accept] = [a.accept, a.later]; }, (l, a) => { a.close = [0, 0, 8, 8]; },
    (l, a) => { a.close = [23, 18, 22, 18]; }, (l, a) => { a.later[0] = 150; },
    (l, a) => { a.later[0] = '108'; }, (l, a) => { a.accept[2] = 0; },
  ]) {
    const copy = structuredClone(layout);
    mutate(copy, copy.lines['star-ask']);
    write(file, JSON.stringify(copy));
    assert.throws(check, /layout|controls|accept left/);
  }
});

test('拒绝用文件链接、硬链接或目录链接替代实绘', t => {
  const { root, dir, check } = fixture(t);
  for (const name of ['star-ask.png', 'layout.json']) {
    const original = join(dir, name), saved = join(root, name);
    linkSync(original, saved);
    assert.throws(check, /link/);
    unlinkSync(saved);
    if (process.platform !== 'win32') {
      renameSync(original, saved);
      symlinkSync(saved, original);
      assert.throws(check, /link/);
      unlinkSync(original);
      renameSync(saved, original);
    }
  }
  const real = join(root, 'real');
  renameSync(dir, real);
  symlinkSync(real, dir, 'junction');
  assert.throws(check, /desktop directory/);
});
