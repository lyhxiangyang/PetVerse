// Encode the actual C++ DIBs. Light and dark rows use these same pixels.
// No assets, window contents or expected poses are used as image inputs.
import assert from 'node:assert/strict';
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, decode, encode, surface } from '../../../../assets/tools/png.mjs';

const [source, out] = process.argv.slice(2);
const main = join(out, 'companion');
const extra = join(out, 'companion-extra');
for (const folder of [main, extra]) mkdirSync(folder, { recursive: true });
const games = ['bubble', 'pop', 'lift', 'demo1', 'demo2', 'demo3', 'invite', 'listen',
               'two', 'reply1', 'reply2', 'reply3'];
const trip = ['point', 'ready', 'air', 'land', 'floor'];
const stride = 114;
let frames = 0;
for (const pack of ['star', 'qingya']) for (const states of [games, trip]) {
  const sheet = surface(stride * states.length, stride * 8);
  for (const [row, size] of [96,104].entries()) for (const [face, facing] of ['right','left'].entries()) {
    for (const [column, state] of states.entries()) {
      for (const dpi of states === trip || state === 'pop' ? [96] : [96,120,144]) {
        const id = [pack, state, size, facing, dpi].join('-');
        const data = readFileSync(join(source, id + '.bgra'));
        const side = size * dpi / 96;
        assert.equal(data.length, side * side * 4, id);
        const rgba = surface(side, side);
        for (let i = 0; i < data.length; i += 4) {
          const a = data[i+3];
          for (let c = 0; c < 3; ++c) {
            const value = data[i+2-c];
            assert.ok(value <= a, id);
            if (a) rgba.data[i+c] = Math.round(value * 255 / a);
          }
          rgba.data[i+3] = a;
        }
        const png = encode(rgba);
        assert.ok(decode(png).data.equals(rgba.data), id);
        writeFileSync(join(extra, id + '.png'), png);
        ++frames;
        if (dpi !== 96) continue;
        if (size === 104 && ['bubble','invite','listen','two'].includes(state))
          writeFileSync(join(main, [pack, state, facing].join('-') + '.png'), png);
        for (const [theme, bg] of [[246,244,237], [25,30,52]].entries()) {
          const block = surface(stride, stride);
          block.data.fill(Buffer.from([...bg,255]));
          const image = surface(side, side);
          for (let i = 0; i < data.length; i += 4) {
            for (let c = 0; c < 3; ++c)
              image.data[i+c] = data[i+2-c] + Math.round(bg[c] * (1 - data[i+3]/255));
            image.data[i+3] = 255;
          }
          const offset = (stride - side) / 2;
          copy(block, image, offset, offset);
          copy(sheet, block, column * stride, (row * 4 + face * 2 + theme) * stride);
        }
      }
    }
  }
  writeFileSync(join(extra, pack + (states === games ? '-games.png' : '-trip.png')), encode(sheet));
}
assert.equal(frames, 312);
assert.equal(readdirSync(main).length, 16);
console.log('PASS 16 portable 104px companion PNGs and', frames, 'DIBs at 96/120/144 DPI, four sheets');
