// Optional portable replay transport. Node only converts straight RGBA PNG
// to/from BGRA. All resizing, facing and pose selection happen in C++.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode, encode } from '../../../../assets/tools/png.mjs';

const [mode, source, output] = process.argv.slice(2);
assert.ok(['prepare', 'save'].includes(mode));
mkdirSync(output, { recursive: true });
for (const name of ['starmoon', 'qingya']) {
  if (mode === 'prepare') {
    const manifest = JSON.parse(readFileSync(join(source, name, 'manifest.json')));
    const bytes = readFileSync(join(source, name, 'atlas.png'));
    assert.equal(createHash('sha256').update(bytes).digest('hex'), manifest.sha256['atlas.png']);
    const { data } = decode(bytes, true, (w, h) => {
      assert.equal(w, manifest.columns * manifest.cell);
      assert.equal(h, manifest.rows * manifest.cell);
      assert.ok(w * h <= 16777216);
    });
    for (let i = 0; i < data.length; i += 4) {
      const scale = data[i + 3] / 255, red = data[i];
      data[i] = Math.round(data[i + 2] * scale);
      data[i + 1] = Math.round(data[i + 1] * scale);
      data[i + 2] = Math.round(red * scale);
    }
    writeFileSync(join(output, name + '.bgra'), data);
    continue;
  }
  for (const clip of ['hide', 'reveal', 'balance', 'fish', 'nap', 'nest', 'point', 'ready', 'air', 'land']) {
    const id = (name === 'starmoon' ? 'star-' : 'qingya-') + clip;
    const data = readFileSync(join(source, id + '.bgra'));
    assert.equal(data.length, 96 * 96 * 4);
    let ink = 0, clear = 0, soft = 0, dark = 0, color = 0;
    for (let i = 0; i < data.length; i += 4) {
      const alpha = data[i + 3];
      if (!alpha) { ++clear; continue; }
      const scale = 255 / alpha, blue = data[i];
      data[i] = Math.round(data[i + 2] * scale);
      data[i + 1] = Math.round(data[i + 1] * scale);
      data[i + 2] = Math.round(blue * scale);
      if (alpha !== 255) { ++soft; continue; }
      ++ink;
      const r = data[i], g = data[i + 1], b = data[i + 2];
      if (g < 140) ++dark;
      if (name === 'starmoon' ? b > g + 26 && b > r + 10 : g > r + 40 && b > r + 40) ++color;
    }
    assert.ok(ink > 96 * 96 / 12 && clear > 96 * 96 / 10 && soft > 15 && dark > 35 && color > 50, id);
    const png = encode({ width: 96, height: 96, data });
    writeFileSync(join(output, id + '.png'), png);
    assert.ok(decode(png).data.equals(data));
    console.log(id, '96x96', { ink, clear, soft, dark, color });
  }
}
if (mode === 'save') assert.equal(readdirSync(output).length, 20);
