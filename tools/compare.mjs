// Compare readbacks from each real renderer against its tile, not against a mock view.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { createCanvas, loadImage } from '@napi-rs/canvas';

const dir = process.argv[2];
const sha = (bytes) => createHash('sha256').update(bytes).digest('hex');
const manifest = JSON.parse(readFileSync('out/frames/manifest.json'));
const size = manifest.pixels;
const sheet = readFileSync('out/frames/' + manifest.atlas);
assert.equal(sha(sheet), manifest.sha256);
const atlas = await loadImage(sheet);

function read(image, x = 0, y = 0) {
  const ctx = createCanvas(size, size).getContext('2d');
  ctx.drawImage(image, x, y, size, size, 0, 0, size, size);
  return ctx.getImageData(0, 0, size, size).data;
}

function diff(a, b) {
  let error = 0, changed = 0, max = 0;
  for (let i = 0; i < a.length; i += 4) {
    let distance = 0;
    for (let k = 0; k < 4; k++) {
      const d = Math.abs(a[i + k] - b[i + k]);
      error += d;
      distance = Math.max(distance, d);
    }
    if (distance) changed++;
    max = Math.max(max, distance);
  }
  return { changed, max, mae: error / a.length };
}

const results = [], seen = new Set();
let previous;
for (const tile of [0, 11, 16, 36, 46]) {
  const ref = read(atlas, tile % manifest.columns * size, Math.floor(tile / manifest.columns) * size);
  const row = { tile }, pair = [];
  for (const app of ['native', 'tauri']) {
    const file = dir + '/' + app + '/tile-' + String(tile).padStart(2, '0') + '.png';
    const bytes = readFileSync(file), image = await loadImage(bytes);
    assert.deepEqual([image.width, image.height], [size, size]);
    const rgba = read(image);
    let opaque = 0, clear = 0, translucent = 0;
    for (let j = 3; j < rgba.length; j += 4) {
      if (!rgba[j]) clear++;
      else if (rgba[j] === 255) opaque++;
      else translucent++;
    }
    assert(clear > size * size * 0.30 && opaque > size * size * 0.22 && translucent > 1000);
    const vsAsset = diff(rgba, ref);
    assert(vsAsset.mae < 1.2, 'Wrong asset, orientation, opacity or colour at ' + file);
    row[app] = { png: sha(bytes), rgba: sha(rgba), clear, translucent, opaque, vsAsset };
    pair.push(rgba);
  }
  row.betweenRenderers = diff(...pair);
  assert(row.betweenRenderers.mae < 1.2, 'Renderers disagree at tile ' + tile);
  if (previous) {
    row.changedSincePrevious = diff(previous, pair[0]).changed;
    assert(row.changedSincePrevious > 1000);
  }
  previous = pair[0];
  seen.add(row.native.rgba);
  results.push(row);
}
assert.equal(seen.size, results.length);
writeFileSync(dir + '/pixels.json', JSON.stringify(results, null, 2) + '\n');
console.log('5 pairs of distinct 384 px transparent readbacks · max A/B MAE ' +
  Math.max(...results.map(row => row.betweenRenderers.mae)));
