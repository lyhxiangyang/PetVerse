// Verify the native handoff independently from the C++ checks. All 16 images
// must trace back to actual frames, including the pose's final mirror bit.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { lstatSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode } from '../../../assets/tools/png.mjs';
import { premultiply, reference } from './chain-report.mjs';

const required = {
  api: 1, events: 102, sizes: [96,104], packs: ['starmoon','qingya'],
  autonomous: true, cross: true, return: true, pat: true, catch: true,
  lift: true, pop: true, demo: true, listen: true, replay: true, double: true, drag: true,
  timing: true, stale: true, interrupt: true, exclusive: true, capability: true, mirror: true,
  privacy: true, reduced: true,
};
const stages = {bubble: [1,3000,0], invite: [6,3500,0], listen: [8,3000,0], two: [8,1501,2]};

function checkPose(data, base, left, stage) {
  const cx = 104 * (left ? .45 : .55), cy = 104 * .72;
  let changed = 0, dark = 0, light = 0;
  for (let y = 0; y < 104; ++y) for (let x = 0; x < 104; ++x) {
    const i = (104 * y + x) * 4, j = (104 * y + (left ? 103 - x : x)) * 4;
    const inside = Math.hypot(x + .5 - cx, y + .5 - cy) <= 10;
    const delta = Math.max(Math.abs(data[i] - base[j]), Math.abs(data[i+1] - base[j+1]),
                           Math.abs(data[i+2] - base[j+2]));
    if (!inside) {
      assert.ok(data[i+3] === base[j+3] && delta <= 3, 'body, direction or cue extent');
      continue;
    }
    assert.ok(base[j+3] >= 8 && data[i+3] >= base[j+3], 'missing body support');
    if (delta > 32) {
      ++changed;
      if (data[i+1] < 110) ++dark;
      if (data[i+1] > 170) ++light;
    }
  }
  assert.ok(changed >= 45 && dark >= 5 && light >= 10, 'missing cue contrast');
  const rgb = (dx, dy) => data.readUIntBE(4 * ((Math.floor(cy) + dy) * 104 + Math.floor(cx) + dx), 3);
  // Interior samples of the highlight, three invitation lights and the
  // listening ring. Filling is always left-to-right, even on a mirrored pet.
  if (stage === 'bubble') assert.equal(rgb(-3,-3), 0xffffff);
  else if (stage === 'invite') {
    assert.ok([-5,0,5].every(x => rgb(x,0) >>> 8 >= 0xffc0), 'three invitation lights');
  } else {
    assert.equal(rgb(0,-8), 0xcfccd6);
    assert.deepEqual([-5,0,5].map(x => rgb(x,0) === 0xffc245),
                     [stage === 'two', stage === 'two', false]);
  }
}

export function checkGuide(folder, prefix, mask) {
  for (const scale of [96,144,192,'narrow']) {
    const dpi = scale === 'narrow' ? 67 : scale;
    const path = join(folder, [prefix, 'help', mask, scale].join('-') + '.png');
    const {data, width, height} = decode(readFileSync(path), false);
    assert.deepEqual([width, height], [Math.round(524 * dpi / 96), Math.round(426 * dpi / 96)]);
    let ink = 0;
    for (let y = Math.ceil(36 * dpi / 96); y < Math.floor(123 * dpi / 96); ++y) {
      for (let x = Math.ceil(102 * dpi / 96); x < Math.floor(244 * dpi / 96); ++x) {
        const i = 4 * (y * width + x);
        if (data[i+3] > 240 && data[i+1] < 170) ++ink;
      }
    }
    assert.ok(ink > 30, 'blank help header');
  }
}

export function checkCompanion(root, report, assets) {
  assert.deepEqual(report, required);
  const folder = join(root, 'companion'), extra = join(root, 'companion-extra');
  assert.ok(lstatSync(folder).isDirectory() && lstatSync(extra).isDirectory());
  const names = new Set(readdirSync(folder));
  const rows = new Map();
  const lines = readFileSync(join(extra, 'frames.csv'), 'utf8').trim().split(/\r?\n/);
  assert.equal(lines.shift(), 'file,seed,width,size,dpi,pixels,awake_ms,event,physical,left,' +
               'support,phase,left_ms,count,verifies,double_ms');
  for (const line of lines) {
    const [file,...fields] = line.split(',');
    assert.ok(!rows.has(file) && fields.length === 15 && fields.every(n => /^\d+$/.test(n)));
    rows.set(file, fields.map(Number));
  }
  for (const [pack, prefix] of [['starmoon','star'], ['qingya','qingya']]) {
    checkGuide(extra, prefix, 7);
    const m = JSON.parse(readFileSync(join(assets, pack, 'manifest.json')));
    const png = readFileSync(join(assets, pack, 'atlas.png'));
    assert.equal(createHash('sha256').update(png).digest('hex'), m.sha256['atlas.png']);
    const image = decode(png);
    const frames = m.actions.find(a => a.id === m.events['pose.base']).frames;
    const cells = new Set(frames.map(n => m.cellMap?.[n] ?? n));
    for (const face of ['right','left']) for (const [stage, expected] of Object.entries(stages)) {
      const id = [prefix,stage,face].join('-');
      const name = id + '.png', source = id + '-104-96.png';
      assert.ok(names.delete(name) && lstatSync(join(folder, name)).isFile(), name);
      const bytes = readFileSync(join(folder, name));
      assert.ok(bytes.equals(readFileSync(join(extra, source))), 'wrong original ' + source);
      const [seed,width,size,dpi,pixels,ms,event,cell,left,support,phase,remaining,count,verifies,click]
        = rows.get(source);
      assert.ok(cells.has(cell) && ms >= 45000, 'not an actual base cell');
      assert.deepEqual([seed,width,size,dpi,pixels,event,left,support,phase,remaining,count,verifies,click],
                       [stage === 'bubble' ? 4 : 15,face === 'left' ? 1000 : 400,104,96,104,1000,
                        Number(face === 'left'),0,...expected,0,500]);
      const rgba = decode(bytes, false, (w,h) => assert.ok(w === 104 && h === 104));
      const data = premultiply(rgba.data), base = reference(image, cell);
      checkPose(data, base, left, stage);
      assert.throws(() => checkPose(data, base, !left, stage));
      for (const other of Object.keys(stages)) {
        if (stage !== other) assert.throws(() => checkPose(data, base, left, other));
      }
    }
  }
  assert.equal(names.size, 0);
  console.log('PASS Windows companion report, 16 original PNGs, framing, mirror, support and wrong-state denials');
}
