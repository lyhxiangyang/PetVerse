// Encode the actual Windows C++ raster. No atlas or expected pose is used
// to construct any output. Each row is a size, direction and backing color.
import assert from 'node:assert/strict';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, encode, surface } from '../../../../assets/tools/png.mjs';
import { checkBubbleImages } from '../../../../tools/bubble-report.mjs';

const [source, out, native] = process.argv.slice(2);
const folder = join(out, 'bubble');
mkdirSync(folder, {recursive:true});
const stride = 114;
const colors = [[243,245,251],[24,32,54]];
const states = ['lift-1','lift-2','pop-1','pop-2','lift-0','pop-0'];
let count = 0;
for (const id of ['star','qingya']) {
  const sheet = surface(stride * states.length, stride * 8);
  for (const [col, state] of states.entries()) for (const [size, n] of [96,104].entries()) {
    const name = id + '-' + state;
    let first;
    for (const [face, direction] of ['right','left'].entries()) {
      const pixels = readFileSync(join(source, [name, n, direction].join('-') + '.bgra'));
      assert.equal(pixels.length, 4*n*n);
      ++count;
      const body = surface(n,n);
      for (let i = 0; i < n*n; ++i) {
        const p = 4*i;
        if (face) assert.equal(pixels.readUInt32BE(p), first.readUInt32BE(4*(i+n-1-2*(i%n))), name);
        const a = body.data[p+3] = pixels[p+3];
        for (let c = 0; c < 3; ++c) {
          assert.ok(pixels[p+2-c] <= a);
          if (a) body.data[p+c] = Math.round(pixels[p+2-c] * 255 / a);
        }
      }
      if (!face) first = pixels;
      if (n === 104 && !face && col < 4) {
        const file = name + '.png';
        writeFileSync(join(folder, file), encode(body));
      }
      for (const [theme, rgb] of colors.entries()) {
        const block = surface(stride,stride);
        block.data.fill(Buffer.from([...rgb,255]));
        const gap = (stride-n)/2;
        for (let y = 0; y < n; ++y) for (let x = 0; x < n; ++x) {
          const pos = 4*(y*n+x);
          const dest = 4*((y+gap)*stride+x+gap);
          for (let c = 0; c < 3; ++c)
            block.data[dest+c] = pixels[pos+2-c] + Math.round(rgb[c]*(255-pixels[pos+3])/255);
        }
        copy(sheet, block, col*stride, (size*4+face*2+theme)*stride);
      }
    }
  }
  writeFileSync(join(out, id + '-bubble.png'), encode(sheet));
}
assert.equal(count, 48);
checkBubbleImages(folder, false);
console.log('PASS 48 Windows C++ frames, exact mirrored bytes and eight 104px production beats');
if (native) {
  const {decode} = await import('../../../../assets/tools/png.mjs');
  checkBubbleImages(native, false);
  for (const id of ['star','qingya']) for (const state of states.slice(0,4)) {
    const file = id + '-' + state + '.png';
    const a = decode(readFileSync(join(folder, file)), false).data;
    const b = decode(readFileSync(join(native, file)), false).data;
    let peak = 0, changed = 0;
    for (let p = 0; p < a.length; p += 4) {
      assert.equal(a[p+3], b[p+3], 'alpha ' + file);
      for (let c = 0; c < 3; ++c) {
        const delta = Math.abs(Math.round(a[p+c]*a[p+3]/255) - Math.round(b[p+c]*b[p+3]/255));
        if (delta) ++changed;
        peak = Math.max(peak, delta);
      }
    }
    console.log(file, 'native vs portable alpha exact, changed premultiplied channels', changed, 'peak', peak);
    assert.ok(peak <= 2, file);
  }
}
