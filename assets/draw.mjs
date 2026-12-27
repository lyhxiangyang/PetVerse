import { createCanvas } from '@napi-rs/canvas';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { renderFrame } from './illustration.mjs';

const dir = 'out/frames';
const manifest = JSON.parse(readFileSync('assets/pack.json'));
const { pixels: size, columns, atlas: file } = manifest;
if (!/^([\w-]+\/)*[\w-]+\.png$/.test(file)) throw new Error('Expected a relative PNG path');
const sheet = createCanvas(size * columns, size * columns), atlas = sheet.getContext('2d');
const hashes = new Set();
const sha = (data) => createHash('sha256').update(data).digest('hex');
function writeChanged(path, bytes) {
  if (!existsSync(path) || !readFileSync(path).equals(bytes)) writeFileSync(path, bytes);
}
mkdirSync(dir, { recursive: true });
let margin = size;
// The drawing layout is independent of action names, ordering and reuse in pack.json.
for (const [name, start, count] of [['idle', 0, 16], ['active', 16, 48]]) {
  for (let i = 0; i < count; ++i) {
    const frame = renderFrame(name, i, count);
    const n = start + i;
    const rgba = frame.getContext('2d').getImageData(0, 0, size, size).data;
    let opaque = 0, clear = 0, edge = size;
    for (let j = 3; j < rgba.length; j += 4) {
      if (rgba[j] === 0) { ++clear; continue; }
      if (rgba[j] === 255) ++opaque;
      const x = (j >> 2) % size, y = Math.floor((j >> 2) / size);
      edge = Math.min(edge, x, y, size - x - 1, size - y - 1);
    }
    margin = Math.min(margin, edge);
    if (edge < 2 || clear < size * size * 0.3 || opaque < size * size * 0.22)
      throw new Error('Alpha or crop check failed at tile ' + n + ': ' + [edge, clear, opaque]);
    hashes.add(sha(rgba));
    atlas.drawImage(frame, n % columns * size, Math.floor(n / columns) * size);
    if (n === 0) {
      writeChanged('out/pet.png', frame.toBuffer('image/png'));
      mkdirSync('out/Pet.iconset', { recursive: true });
      for (const pt of [16, 32, 128, 256, 512]) {
        for (const scale of [1, 2]) {
          const size = pt * scale, icon = createCanvas(size, size);
          icon.getContext('2d').drawImage(frame, 0, 0, size, size);
          writeFileSync('out/Pet.iconset/icon_' + pt + 'x' + pt + (scale === 2 ? '@2x' : '') + '.png',
            icon.toBuffer('image/png'));
        }
      }
      execFileSync('iconutil', ['-c', 'icns', 'out/Pet.iconset', '-o', 'out/Pet.icns']);
    }
  }
}
if (hashes.size !== columns ** 2) throw new Error('Duplicate frames detected');
const png = sheet.toBuffer('image/png');
manifest.sha256 = sha(png);
mkdirSync(dir + '/' + file.split('/').slice(0, -1).join('/'), { recursive: true });
writeChanged(dir + '/' + file, png);
writeChanged(dir + '/manifest.json', Buffer.from(JSON.stringify(manifest, null, 2) + '\n'));
console.log(hashes.size + ' distinct RGBA frames · min clear border ' + margin + ' px · atlas ' + manifest.sha256);
