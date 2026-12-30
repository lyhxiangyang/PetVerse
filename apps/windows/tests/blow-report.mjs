// Read only the real, private Win32 output. All damaged candidates live in
// a disposable directory separate from both captures and author assets.
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { decode, encode, surface, tile } from '../../../assets/tools/png.mjs';
import { checkBubble, checkBubbleImages } from '../../../tools/bubble-report.mjs';
import { reference } from '../../../tools/cell-report.mjs';

export function checkPanel(root) {
  const panel = join(root, 'bubble-panel');
  const seen = new Set();
  const inspect = (name, w, h, state = false) => {
    const image = decode(readFileSync(join(panel, name + '.png')), false);
    assert.deepEqual([image.width, image.height], [w, h], name);
    if (state) {
      const body = image.data.toString('base64');
      assert.ok(!seen.has(body), 'repeated panel ' + name);
      seen.add(body);
    }
  };
  for (const name of ['idle', 'blowing', 'wind', 'lift', 'pop']) inspect(name, 304, 204, true);
  inspect('contrast', 248, 204);
  for (const dpi of [96, 144, 192]) for (const [mode, width] of [['normal',304],['compact',248]]) {
    const name = mode + '-' + dpi, w = width * dpi / 96, h = 204 * dpi / 96;
    inspect(name, w, h);
    for (const back of ['light','dark']) inspect(join(back, name), w + 64, h + 64);
  }
  for (const back of ['light','dark']) inspect(join(back, 'idle'), 368, 268);
  const guides = [];
  for (const mode of ['neither','blow','jump','both']) {
    const guide = decode(readFileSync(join(panel,'help',mode + '.png')), false);
    assert.deepEqual([guide.width, guide.height], [524,426], mode);
    for (const prior of guides) {
      assert.ok(!guide.data.equals(prior), 'repeated capability help ' + mode);
      for (let y = 0; y < 94; ++y) {
        const start = (y * 524 + 404) * 4;
        assert.ok(guide.data.subarray(start, start + 31*4).equals(prior.subarray(start, start + 31*4)),
          'play tip changed bookmark pixels ' + mode);
      }
    }
    guides.push(guide.data);
  }
}

export function checkBlow(root, report) {
  checkBubble(report.bubble);
  checkBubbleImages(join(root, 'bubble'), false);
  checkPanel(root);
  console.log('PASS  Windows bubble report, eight matching 104px beats, five control states, DPI layouts and four help configurations');
}

function damagedReports(valid) {
  let count = 0;
  function reject(candidate) {
    assert.throws(() => checkBubble(candidate));
    ++count;
  }
  for (const key of Object.keys(valid)) {
    const removed = { ...valid };
    delete removed[key];
    reject(removed);
    for (const wrong of [null, false, -1, 'true', [], {}]) reject({ ...valid, [key]: wrong });
  }
  for (const wrong of [null, [], true, { ...valid, extra: 1 }, { ...valid, events: 100 },
    { ...valid, packs: ['qingya','starmoon'] }, { ...valid, sizes: [104,96] }]) reject(wrong);
  console.log('PASS  rejected', count, 'invalid bubble objects');
}

// Used only for substitutions in negative cases. Positive evidence always
// comes directly from the captured controls and rendered pet.
function substitute(cell, n) {
  const bytes = reference(cell, n), out = surface(n,n);
  for (let i = 0; i < bytes.length; i += 4) {
    const a = out.data[i+3] = bytes[i+3];
    if (a) for (let c = 0; c < 3; ++c) out.data[i+c] = Math.min(255, Math.round(bytes[i+c]*255/a));
  }
  return encode(out);
}

function damagedImages(source) {
  checkBubbleImages(source, false);
  const originals = new Map(readdirSync(source).map(name => [name, readFileSync(join(source, name))]));
  const scratch = mkdtempSync(join(tmpdir(), 'win-bubble-'));
  const counts = {};
  const reject = (name, kind, bytes) => {
    const path = join(scratch, name);
    if (bytes) writeFileSync(path, bytes);
    else rmSync(path);
    assert.throws(() => checkBubbleImages(scratch, false), e => e.message.includes(name), kind);
    counts[kind] = (counts[kind] ?? 0) + 1;
    writeFileSync(path, originals.get(name));
  };
  try {
    for (const [name, png] of originals) writeFileSync(join(scratch, name), png);
    for (const [id, prefix, cells, other] of [
      ['starmoon','star',[255,59,198,197],[238,55,200,196]],
      ['qingya','qingya',[214,215,217,218],[219,187,219,219]],
    ]) {
      const atlas = decode(readFileSync(join(import.meta.dirname, '../../../assets', id, 'atlas.png')));
      for (const [i, index] of cells.entries()) {
        const name = [prefix, i < 2 ? 'lift' : 'pop', i % 2 + 1].join('-') + '.png';
        const image = decode(originals.get(name), false), n = image.width, cell = tile(atlas, index);
        for (const [key, png] of originals) if (key !== name) reject(name, 'swapped', png);
        reject(name, 'missing');
        reject(name, 'empty', encode(surface(n,n)));
        reject(name, 'raw256', encode(cell));
        reject(name, 'wrongScale', substitute(cell, 208));
        reject(name, 'otherPose', substitute(tile(atlas, other[i]), n));
        const mirror = surface(n,n);
        for (let j = 0; j < n*n; ++j)
          mirror.data.writeUInt32BE(image.data.readUInt32BE(4*j), 4*(j+n-1-2*(j%n)));
        reject(name, 'mirrored', encode(mirror));
        for (const a of [1,7,16,21,24,255]) {
          image.data.writeUInt32BE(0x835ae500+a, 0);
          reject(name, 'background', encode(image));
        }
        // At an empty pixel beside faint ink, a new high-coverage color
        // cannot be an interpolation fringe. Do not relax the 104px gate.
        if (name === 'star-lift-2.png') {
          const expected = reference(cell, n);
          const test = decode(originals.get(name), false);
          let at = 0;
          for (let j = n+1; !at && j < n*n-n-1; ++j) {
            if (expected[j*4+3] || test.data[j*4+3] || j%n === 0 || j%n === n-1) continue;
            const max = Math.max(...[-n-1,-n,-n+1,-1,1,n-1,n,n+1].map(d => expected[(j+d)*4+3]));
            if (max > 0 && max < 84) at = 4*j;
          }
          assert.ok(at);
          for (const pixel of [0x00ff0015,0x00000015,0xffce7919,0xffce7950,0x7979eeff]) {
            test.data.writeUInt32BE(pixel, at);
            reject(name, 'unsupportedFringe', encode(test));
          }
        }
      }
    }
    const extra = join(scratch, 'extra.png');
    writeFileSync(extra, originals.values().next().value);
    assert.throws(() => checkBubbleImages(scratch, false), /unexpected bubble files/);
    rmSync(extra);
    counts.extra = 1;
    checkBubbleImages(scratch, false);
    for (const [name, bytes] of originals) assert.ok(bytes.equals(readFileSync(join(source, name))));
    console.log('PASS  rejected', Object.values(counts).reduce((a,b) => a+b), JSON.stringify(counts));
  } finally {
    rmSync(scratch, {recursive:true, force:true});
  }
}

if (import.meta.main) {
  const root = process.argv[2];
  const report = JSON.parse(readFileSync(join(root, 'report.json')));
  checkBlow(root, report);
  damagedReports(report.bubble);
  damagedImages(join(root, 'bubble'));
}
