// The portable stream writes the exact C++ raster in premultiplied BGRA.
// Only encode and arrange here. No replacement poses or invented markers.
import assert from 'node:assert/strict';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, encode, surface } from '../../../../assets/tools/png.mjs';
import { checkChainImages, checkChainReport } from '../chain-report.mjs';

const [source, assets, output] = process.argv.slice(2);
const folder = join(output, 'chain');
mkdirSync(folder, { recursive: true });
const states = ['pair-hint','pair-end','repeat-hint','repeat-end',
                'calm','play','cozy','look','tap','stretch'];
const gap = 10, stride = 104 + gap;
for (const pack of ['star','qingya']) {
  const sheet = surface(gap + stride * states.length, gap + stride * 8);
  for (const [row, value] of [96, 104].entries()) for (const [face, direction] of ['right','left'].entries()) {
    for (const [column, pose] of states.entries()) {
      const name = pack + '-' + pose;
      const data = readFileSync(join(source, [name,value,direction].join('-') + '.bgra'));
      assert.equal(data.length, value * value * 4);
      const rgba = surface(value, value);
      for (let i = 0; i < data.length; i += 4) {
        const a = data[i + 3];
        if (!a) continue;
        for (let c = 0; c < 3; ++c) rgba.data[i+c] = Math.round(255 * data[i+2-c] / a);
        rgba.data[i+3] = a;
      }
      if (value === 104 && !face && column < 4) writeFileSync(join(folder, name + '.png'), encode(rgba));
      for (const [theme, bg] of [[242,240,231], [28,35,55]].entries()) {
        const block = surface(stride, stride);
        block.data.fill(Buffer.from([...bg,255]));
        const image = surface(value, value);
        for (let i = 0; i < data.length; i += 4) {
          for (let c = 0; c < 3; ++c)
            image.data[i + c] = data[i + 2 - c] + Math.round(bg[c] * (1 - data[i+3]/255));
          image.data[i+3] = 255;
        }
        const offset = (stride - value) / 2;
        copy(block, image, offset, offset);
        copy(sheet, block, gap / 2 + column * stride, gap / 2 + (row * 4 + face * 2 + theme) * stride);
      }
    }
  }
  writeFileSync(join(output, pack + '-light-dark.png'), encode(sheet));
}
const report = JSON.parse(readFileSync(join(source, 'chain.json')));
checkChainReport(report, true);
checkChainImages(folder, assets, true);
writeFileSync(join(output, 'chain.json'), JSON.stringify(report, null, 2) + '\n');
