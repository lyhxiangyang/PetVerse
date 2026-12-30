import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, renameSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { decode, encode, surface, tile } from '../../assets/tools/png.mjs';
import { checkLedge, checkLedgeImages, checkRoam, checkRoamImages } from '../check-native-report.mjs';
import { bindings, read } from '../native-pack.mjs';
import { ledge, pictures, roam, scaleCell, sourceCells } from './roam-fixtures.mjs';

function folder(t, group, originals) {
  const root = mkdtempSync(join(tmpdir(), 'petverse-scenes-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, group);
  mkdirSync(dir);
  for (const [name, bytes] of originals) writeFileSync(join(dir, name), bytes);
  return dir;
}

const atlas = pack => decode(readFileSync(join(import.meta.dirname, '../../assets', pack, 'atlas.png')));

for (const [group, report, validate, verify, count] of [
  ['roam', roam, checkRoam, checkRoamImages, 8],
  ['ledge', ledge, checkLedge, checkLedgeImages, 20],
]) {
  const cells = sourceCells(group);
  const originals = pictures(cells);
  const first = originals.keys().next().value;

  test(group + ' 的字段、类型、顺序与各项回放结论均须精确', () => {
    validate(report);
    for (const wrong of [undefined, null, 1, [], true, 'true']) {
      assert.throws(() => validate(wrong), new RegExp(group + ' object'));
    }
    assert.throws(() => validate({ ...report, bounds: [] }), new RegExp('unexpected ' + group + ' data'));
    for (const [key, value] of Object.entries(report)) {
      const bad = Array.isArray(value) ?
        [value.toReversed(), value.slice(1), [...value, value[0]], value.with(0, value[1]), value.join(','), { ...value },
          value.map(v => typeof v === 'string' ? v.toUpperCase() : String(v))] :
        value === true ? [false, 0, 1, 'true', [], {}] : [0, true, 82, 88, 89, 97, 98, 99, 100, 101, String(value)];
      for (const wrong of [undefined, null, ...bad]) {
        assert.throws(() => validate({ ...report, [key]: wrong }), new RegExp(group + '\\.' + key));
      }
    }
  });

  test(group + ' 双包实绘按图集和动作分别匹配，兼容镜像、两档尺寸及高分屏', t => {
    assert.equal(originals.size, count);
    const dir = folder(t, group, originals);
    verify(dir);
    for (const size of [96, 104, 144, 192, 208, 312]) {
      for (const [name, bytes] of pictures(cells, size, true)) writeFileSync(join(dir, name), bytes);
      verify(dir);
    }
  });

  test(group + ' 拒绝缺图、截断、CRC 错、透明、纯色、裁切、过小和过量文件', t => {
    const dir = folder(t, group, originals);
    const check = () => verify(dir);
    const blank = surface(96, 96), clear = encode(blank);
    blank.data.fill(255);
    const flat = encode(blank);
    for (const [name, data] of originals) {
      const file = join(dir, name), pattern = new RegExp(name);
      unlinkSync(file);
      assert.throws(check, pattern);
      mkdirSync(file);
      assert.throws(check, new RegExp('regular ' + group + ' image'));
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
    assert.throws(check, new RegExp('unexpected ' + group + ' files'));
    unlinkSync(join(dir, 'extra.json'));
    writeFileSync(join(dir, first), Buffer.alloc(8 * 1024 * 1024 + 1));
    assert.throws(check, new RegExp('oversized ' + group + ' image'));
  });

  test(group + ' 换包、错阶段、放大改码或改透明处 RGB 不能冒充另一张图', t => {
    const dir = folder(t, group, originals);
    for (const [name, original] of originals) {
      const file = join(dir, name);
      for (const [other, bytes] of originals) {
        if (name === other) continue;
        writeFileSync(file, bytes);
        assert.throws(() => verify(dir), new RegExp(name), other + ' as ' + name);
      }
      writeFileSync(file, original);
    }
    const [from, to] = group === 'roam' ? ['qingya-hang.png', 'qingya-climb.png'] :
      ['qingya-land.png', 'qingya-ready.png'];
    const copy = scaleCell(cells.get(from), 192);
    for (let i = 0; i < copy.data.length; i += 4) {
      if (!copy.data[i + 3]) copy.data.writeUInt32BE(0x98223300, i);
    }
    copy.data.writeUInt32BE(0xff2233ff, 4 * (100 * 192 + 96));
    writeFileSync(join(dir, to), encode(copy, { filtered: true }));
    assert.throws(() => verify(dir), new RegExp(to));
  });

  test(group + ' 图片和目录不能用指向其它位置的链接替代', t => {
    const dir = folder(t, group, originals), saved = join(dir, '..', 'saved');
    if (process.platform !== 'win32') {
      const file = join(dir, first);
      renameSync(file, saved);
      symlinkSync(saved, file);
      assert.throws(() => verify(dir), new RegExp('regular ' + group + ' image'));
      unlinkSync(file);
      renameSync(saved, file);
    }
    renameSync(dir, saved);
    symlinkSync(saved, dir, 'junction');
    assert.throws(() => verify(dir), new RegExp(group + ' directory'));
  });

  if (group === 'roam') {
    test('晴芽的两组自主变体逐动作号验原地画格，换成星月、过渡或空格不能通过', t => {
      const dir = folder(t, group, originals);
      const file = join(dir, 'qingya-rest.png');
      const source = atlas('qingya'), m = read('assets/qingya/manifest.json');
      const { variants } = bindings(m);
      for (const [key, codes] of [['idle.play', [30, 27]], ['idle.wave', [8, 32]]]) {
        const actions = variants(key);
        assert.deepEqual(actions.map(action => m.actions.indexOf(action) + 1), codes);
        for (const action of actions) for (const index of new Set(action.frames)) {
          writeFileSync(file, encode(scaleCell(tile(source, index), 104, true)));
          verify(dir);
        }
      }
      for (const index of [96, 220, 221, 222, 223]) {
        writeFileSync(file, encode(scaleCell(tile(source, index), 104)));
        assert.throws(() => verify(dir), /qingya-rest/);
      }
      writeFileSync(file, originals.get('qingya-rest.png'));
      for (const name of ['star-rest.png', 'qingya-rise.png']) {
        for (const index of [76, 114]) {
          writeFileSync(join(dir, name), encode(scaleCell(tile(source, index), 96)));
          assert.throws(() => verify(dir), new RegExp(name));
        }
        writeFileSync(join(dir, name), originals.get(name));
      }
    });

    test('与原地活动轮廓相近的其他实格仍须拒绝', t => {
      const dir = folder(t, group, originals);
      for (const [name, pack, similar] of [
        ['star-rest.png', 'starmoon', [95, 96, 98, 99, 100, 101, 110, 117, 134, 135, 136, 144]],
        ['qingya-rest.png', 'qingya', [5, 82]],
      ]) {
        const source = atlas(pack);
        for (const index of similar) {
          writeFileSync(join(dir, name), encode(scaleCell(tile(source, index), 104, true)));
          assert.throws(() => verify(dir), new RegExp(name));
        }
        writeFileSync(join(dir, name), originals.get(name));
      }
    });
  } else {
    test('藏脸和探头各可用共享格，二图不得重复同一原画，过渡与空格也无效', t => {
      const dir = folder(t, group, originals);
      for (const [prefix, pack, index, other] of [
        ['star', 'starmoon', 226, [205, 225]], ['qingya', 'qingya', 175, [96, 174, 202, 209, 214, 223]],
      ]) {
        const source = atlas(pack);
        const hide = prefix + '-hide.png', reveal = prefix + '-reveal.png';
        const shared = tile(source, index);
        writeFileSync(join(dir, hide), encode(scaleCell(shared, 104)));
        verify(dir);
        writeFileSync(join(dir, reveal), encode(scaleCell(shared, 192, true)));
        assert.throws(() => verify(dir), /repeated ledge cell/);
        writeFileSync(join(dir, hide), originals.get(hide));
        verify(dir);
        for (const i of other) {
          writeFileSync(join(dir, reveal), encode(scaleCell(tile(source, i), 96)));
          assert.throws(() => verify(dir), new RegExp(reveal));
        }
        writeFileSync(join(dir, reveal), originals.get(reveal));
      }
    });
  }
}
