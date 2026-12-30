// Independent pixel oracle for both PNG transports. Compare in premultiplied
// space so a PNG round trip cannot amplify noise in translucent edge pixels.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { lstatSync, readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { decode, tile } from '../../../assets/tools/png.mjs';

export function checkChainReport(chain, attacks = false) {
  assert.deepEqual(chain, {
    api: 1, events: 102, packs: ['starmoon', 'qingya'], sizes: [96, 104],
    pair: true, repeat: true, expiry: true, timing: true, interrupt: true, hover: true,
    rewards: true, reduced: true, mirror: true, hit: true, reunion: true, answers: true, privacy: true,
  });
  if (attacks) {
    for (const key of Object.keys(chain)) {
      const altered = { ...chain };
      delete altered[key];
      assert.throws(() => checkChainReport(altered));
      assert.throws(() => checkChainReport({ ...chain, [key]: false }));
    }
    for (const bad of [{ ...chain, hit: 1 }, { ...chain, events: 98 }, { ...chain, extra: true }])
      assert.throws(() => checkChainReport(bad));
    console.log('PASS strict chain dictionary and wrong types, missing fields, false and extra fields rejected');
  }
}

export function premultiply(bytes) {
  const result = Buffer.from(bytes);
  for (let i = 0; i < result.length; i += 4)
    for (let c = i; c < i + 3; ++c) result[c] = Math.round(bytes[c] * bytes[i + 3] / 255);
  return result;
}

export function reference(image, physical) {
  const src = premultiply(tile(image, physical, 256).data);
  const out = Buffer.alloc(104 * 104 * 4);
  for (let y = 0; y < 104; ++y) for (let x = 0; x < 104; ++x) {
    const value = [0, 0, 0, 0];
    const left = x * 256, top = y * 256;
    for (let sy = Math.floor(top / 104); sy * 104 < top + 256; ++sy) {
      const dy = Math.min(top + 256, (sy + 1) * 104) - Math.max(top, sy * 104);
      for (let sx = Math.floor(left / 104); sx * 104 < left + 256; ++sx) {
        const dx = Math.min(left + 256, (sx + 1) * 104) - Math.max(left, sx * 104);
        for (let i = 0; i < 4; ++i) value[i] += src[4 * (sy * 256 + sx) + i] * dx * dy;
      }
    }
    if (Math.round(value[3] / 65536) >= 8)
      for (let i = 0; i < 4; ++i) out[4 * (y * 104 + x) + i] = Math.round(value[i] / 65536);
  }
  return out;
}

// Interior colour samples are fully opaque, away from supersampled edges.
// In particular, exchanging the feather and star would otherwise keep the
// exact same underlying pose, anchor and bounding box.
function checkGlyph(pixels, rule) {
  const samples = {
    feather: [[0,-3,0xbfe2ff], [3,0,0xfffdf5]],
    star: [[0,0,0xffc041], [-3,0,0xffc041]],
    drop: [[0,0,0x42d0f6], [0,3,0x42d0f6]],
    ripple: [[0,-3,0x42d0f6], [6,3,0x88f4e6]],
  };
  const [x,y] = rule.at.map(n => Math.floor(n * 104));
  for (const [dx,dy,rgb] of samples[rule.mark]) {
    const index = ((y + dy) * 104 + x + dx) * 4;
    assert.ok(pixels.readUIntBE(index, 3) === rgb && pixels[index + 3] === 255, 'wrong ' + rule.mark);
  }
}

function compare(pixels, expected, name, at) {
  assert.equal(pixels.length, expected.length);
  let changed = 0, dark = 0, light = 0;
  const cx = at?.[0] * 104, cy = at?.[1] * 104;
  for (let i = 0; i < pixels.length; i += 4) {
    const delta = [0,1,2,3].map(n => Math.abs(pixels[i + n] - expected[i + n]));
    if (!delta[3] && Math.max(...delta) <= 3) continue;
    const x = i / 4 % 104, y = Math.floor(i / 416);
    assert.ok(at && Math.abs(x + .5 - cx) <= 10 && Math.abs(y + .5 - cy) <= 10,
      name + ' changed body outside marker at ' + x + ',' + y);
    assert.ok(pixels[i + 3] >= expected[i + 3], name + ' erased body');
    if (Math.max(...delta) > 32) {
      ++changed;
      if (pixels[i + 1] < 100) ++dark;
      if (pixels[i + 1] > 170) ++light;
    }
  }
  if (at) {
    assert.ok(expected[4 * (Math.floor(cy) * 104 + Math.floor(cx)) + 3] >= 8, 'anchor missed ink');
    assert.ok(changed >= 65 && dark >= 8 && light >= 15, name + ' missing two-tone mark');
  }
}

export function checkChainImages(folder, assets, attacks = false) {
  assert.ok(lstatSync(folder).isDirectory());
  const files = new Set(readdirSync(folder));
  const prior = [];
  for (const [pack, prefix, home, endCells] of [
    ['starmoon', 'star', 94, [253, 254]], ['qingya', 'qingya', 6, [204, 206]],
  ]) {
    const manifest = JSON.parse(readFileSync(join(assets, pack, 'manifest.json')));
    const png = readFileSync(join(assets, pack, 'atlas.png'));
    assert.equal(createHash('sha256').update(png).digest('hex'), manifest.sha256['atlas.png']);
    const atlas = decode(png);
    const base = reference(atlas, home);
    for (const [index, kind] of ['pair', 'repeat'].entries()) {
      const rule = manifest.chains.find(r => (r.from === r.to) === (kind === 'repeat'));
      const ending = reference(atlas, endCells[index]);
      for (const stage of ['hint','end']) {
        const name = [prefix,kind,stage].join('-') + '.png';
        const file = join(folder, name);
        const stat = lstatSync(file);
        assert.ok(files.delete(name) && stat.isFile() && stat.size >= 512 && stat.size <= 100000, name);
        const image = decode(readFileSync(file), false, (w, h) => assert.deepEqual([w,h], [104,104]));
        const pixels = premultiply(image.data);
        for (const other of prior) assert.ok(!pixels.equals(other), 'duplicate ' + name);
        prior.push(pixels);
        const hint = stage === 'hint';
        compare(pixels, hint ? base : ending, name, hint && rule.at);
        if (hint) checkGlyph(pixels, rule);
        if (attacks) {
          const forged = Buffer.from(pixels);
          forged.writeUInt32BE(0x4271afff, 0);
          assert.throws(() => compare(forged, hint ? base : ending, name, hint && rule.at), /outside marker/);
          if (hint) {
            const swapped = { ...rule, mark: rule.mark === 'star' ? 'feather' : 'star' };
            assert.throws(() => checkGlyph(pixels, swapped), /wrong/);
            assert.throws(() => compare(base, base, name, rule.at), /missing two-tone/);
            assert.throws(() => compare(pixels, base, name, [.1,.1]), /outside marker/);
          } else assert.throws(() => compare(base, ending, name, false), /outside marker/);
        }
      }
    }
  }
  assert.equal(files.size, 0, 'unexpected chain file');
  console.log('PASS Windows eight 104px chain images, exact pose, local mark and alpha' +
              (attacks ? ', wrong pose or glyph, erased, displaced and forged pixels rejected' : ''));
}
