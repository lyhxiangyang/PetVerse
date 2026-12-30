import assert from 'node:assert/strict';
import { linkSync, mkdirSync, mkdtempSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { decode, encode, surface } from '../../assets/tools/png.mjs';
import { checkManagement, checkManagementImages } from '../check-native-report.mjs';
import { management, managementPage, managementPictures } from './management-fixtures.mjs';

test('management 仅收二十项，拒绝缺失、嵌套、类型替身和额外数据', () => {
  checkManagement(management);
  assert.equal(Object.keys(management).length, 20);
  for (const value of [null, undefined, true, 1, 'true', [], {}, { management }]) {
    assert.throws(() => checkManagement(value), /management/);
  }
  for (const [key, expected] of Object.entries(management)) {
    const { [key]: _, ...rest } = management;
    const wrong = Array.isArray(expected) ?
      [expected.slice(1), expected.toReversed(), expected.with(0, expected[1]), [...expected, expected[0]]] :
      [true, false, 0, -1, 1, 11999, 12000, 12001, -0, NaN, Infinity].filter(v => !Object.is(v, expected));
    const field = new RegExp('management\\.' + key);
    assert.throws(() => checkManagement(rest), field);
    for (const value of [null, undefined, String(expected), {}, [], ...wrong]) {
      assert.throws(() => checkManagement({ ...management, [key]: value }), field);
    }
    assert.throws(() => checkManagement(Object.assign(Object.create({ [key]: expected }), rest)), /management/);
  }
  for (const key of ['manual', 'menu_switch', 'actions', 'instance_id', 'input', 'extra']) {
    assert.throws(() => checkManagement({ ...management, [key]: true }), /unexpected management/);
  }
});

test('正式管理标题、位置和两包顺序固定，预览、LOCAL 和键盘列表不得混入', () => {
  const { items } = management;
  for (const index of items.keys()) {
    for (const item of ['查看身份卡...', '改名...', '恢复自主活动', '键盘操作…', '包内表演', '摸一摸',
      '击掌', '结束预览', '切换伙伴', '设置(&S)', '—', false, 0, { title: items[index] }]) {
      assert.throws(() => checkManagement({ ...management, items: items.with(index, item) }), /management\.items/);
    }
  }
  assert.throws(() => checkManagement({ ...management, packs: ['star', 'qingya'] }), /management\.packs/);
});

const macPages = managementPictures(), winPages = managementPictures(false);
function fixture(t, mac, pages = mac ? macPages : winPages) {
  const root = mkdtempSync(join(tmpdir(), 'petverse-guide-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'management');
  mkdirSync(dir);
  const file = name => join(dir, name);
  for (const [name, bytes] of pages) writeFileSync(file(name), bytes);
  const verify = () => checkManagementImages(dir, mac);
  const reject = (name, bytes, pattern) => {
    writeFileSync(file(name), bytes);
    assert.throws(verify, error => {
      assert.ok(error.message.includes(name) && !error.message.includes(root));
      assert.match(error.message, pattern);
      return true;
    });
    writeFileSync(file(name), pages.get(name));
  };
  return { dir, root, file, verify, reject, pages };
}

function enlarged(image, scale) {
  const result = surface(image.width * scale, image.height * scale);
  for (let y = 0; y < result.height; y++) for (let x = 0; x < result.width; x++) {
    const i = 4 * (image.width * Math.floor(y / scale) + Math.floor(x / scale));
    result.data.writeUInt32BE(image.data.readUInt32BE(i), 4 * (result.width * y + x));
  }
  return encode(result);
}

test('Mac 两版必须按宿主固定 2x 实绘，Windows 必须同时有原生 100% 和 150% 栅格', t => {
  const mac = fixture(t, true), single = fixture(t, true, managementPictures(true, 1)), win = fixture(t, false);
  for (const [group, scales] of [[mac, [2, 2, 2, 2]], [win, [1, 1, 1.5, 1.5]]]) {
    assert.deepEqual(Object.values(group.verify()).map(page => page.scale), scales);
  }
  assert.throws(single.verify, /scale/);
  mac.reject('qingya-636.png', single.pages.get('qingya-636.png'), /scale/);
  mac.reject('star-308.png', enlarged(decode(single.pages.get('star-308.png')), 2), /raster scale/);
  win.reject('star-150.png', enlarged(decode(winPages.get('star-100.png')), 1.5), /raster scale/);
  for (const [group, name, bad] of [[mac, 'star-308.png', [[615, 892], [616, 891], [616, 446], [924, 1338]]],
    [win, 'star-100.png', [[523, 426], [524, 425], [655, 533], [1048, 852]]],
    [win, 'star-150.png', [[524, 426], [786, 638], [785, 639]]]]) {
    for (const [w, h] of bad) group.reject(name, encode(surface(w, h)), /dimensions/);
  }
  assert.throws(() => checkManagementImages(win.dir, true), /missing management image/);
  assert.throws(() => checkManagementImages(mac.dir, false), /missing management image/);
});

for (const mac of [true, false]) {
  const platform = mac ? 'Mac' : 'Windows';
  test(platform + ' 四张均独立核对角色与原始头像，杜绝重复、串包和只换头像的复制品', t => {
    const { reject, pages } = fixture(t, mac);
    for (const variant of mac ? [308, 636] : [100, 150]) {
      for (const role of ['star', 'qingya']) {
        const name = role + '-' + variant + '.png', other = role === 'star' ? 'qingya' : 'star';
        reject(name, pages.get(other + '-' + variant + '.png'), /portrait/);
        reject(name, encode(managementPage(role, variant, 2, { face: other })), /portrait/);
        const copy = managementPage(role, variant, 2, { text: other });
        copy.data.writeUInt32BE(0x000000ff, 4 * (copy.width * 200 + 60));
        reject(name, encode(copy, { filtered: true }), /repeated help text/);
      }
    }
  });

  test(platform + ' 空图、隐藏颜色、平涂和局部抹去标题、书签、正文或按钮均不得通过', t => {
    const { reject, pages } = fixture(t, mac);
    const first = mac ? 'star-308.png' : 'star-100.png';
    const image = decode(pages.get(first));
    for (let i = 3; i < image.data.length; i += 4) image.data[i] = 0;
    reject(first, encode(image), /invisible portrait/);
    image.data.fill(255);
    reject(first, encode(image), /portrait/);
    const regions = mac ? [
      [44, 7, 24, 60, /bookmark/], [84, 52, 110, 33, /title/], [31, 92, 240, 250, /help text/],
      [26, 365, 120, 34, /keyboard/], [250, 46, 28, 28, /close/], [166, 363, 110, 38, /confirmation/],
    ] : [
      [404, 3, 30, 64, /bookmark/], [102, 34, 142, 30, /title/], [29, 154, 212, 163, /help text/],
      [52, 353, 168, 40, /keyboard/], [463, 34, 36, 36, /close/], [311, 350, 164, 47, /confirmation/],
      [283, 154, 212, 163, /right page/],
    ];
    for (const [x, y, w, h, pattern] of regions) {
      const page = decode(pages.get(first));
      const scale = mac ? 2 : 1;
      for (let row = y * scale; row < (y + h) * scale; row++) {
        const start = 4 * (row * page.width + x * scale);
        page.data.fill(255, start, start + 4 * w * scale);
      }
      reject(first, encode(page), pattern);
    }
  });

  test(platform + ' 只收四张有界普通 PNG，拒绝缺图、额外路径、链接、超限、截断与 CRC 错误', t => {
    const { root, dir, file, pages, verify, reject } = fixture(t, mac);
    for (const [name, bytes] of pages) {
      unlinkSync(file(name));
      assert.throws(verify, /missing management image/);
      mkdirSync(file(name));
      assert.throws(verify, /regular file|unexpected link/);
      rmSync(file(name), { recursive: true });
      const bad = Buffer.from(bytes);
      bad[bad.length - 1] ^= 1;
      reject(name, bad, /CRC/);
      reject(name, bytes.subarray(0, 33), /PNG/);
    }
    const [first, bytes] = pages.entries().next().value;
    reject(first, Buffer.alloc(0), /1 byte/);
    reject(first, Buffer.alloc(8 * 1024 * 1024 + 1), /8 MiB/);
    for (const extra of ['another.png', 'notes.txt']) {
      writeFileSync(file(extra), bytes);
      assert.throws(verify, /unexpected management files/);
      unlinkSync(file(extra));
    }
    const saved = join(root, 'saved.png');
    renameSync(file(first), saved);
    linkSync(saved, file(first));
    assert.throws(verify, /unexpected link/);
    unlinkSync(file(first));
    if (process.platform !== 'win32') {
      symlinkSync(saved, file(first));
      assert.throws(verify, /regular file/);
      unlinkSync(file(first));
    }
    renameSync(saved, file(first));
    renameSync(dir, join(root, 'saved'));
    symlinkSync(join(root, 'saved'), dir, 'junction');
    assert.throws(verify, /management directory/);
  });
}
