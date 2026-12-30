// Valid pack fixtures with no travel, body zones, menus or 17xx events.
// The last variant has a second base cell with a hole at the actual anchor.
import { createHash } from 'node:crypto';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { copy, decode, encode, tile } from '../../../assets/tools/png.mjs';
import { authorBubble } from '../../../tools/bubble-preview.mjs';

const folder = process.argv[2];
for (const name of ['onlyBubble', 'onlyRhythm', 'neither', 'legacy', 'noPat', 'noAnchor']) {
  const { manifest: m, files } = authorBubble('bubbleOnly');
  if (name === 'onlyRhythm' || name === 'legacy' || name === 'neither') {
    m.actions.length = 1;
    delete m.events['bubble.lift'];
    delete m.events['bubble.pop'];
  }
  if (name === 'legacy') m.schema = 6;
  if (name === 'onlyRhythm') {
    for (const [i, id] of ['first', 'second', 'third'].entries()) {
      m.actions.push({ id, frames: [i + 1], ms: [160] });
      m.events['echo.' + id] = id;
    }
  }
  if (name !== 'noPat') {
    m.actions.push({ id: 'pat', frames: [0], ms: [320] });
    m.events['touch.pat'] = 'pat';
  }
  const atlas = decode(files['atlas.png']);
  const base = tile(atlas, 0, m.cell);
  for (let y = 64; y < 112; ++y) base.data.fill(Buffer.from([76, 104, 210, 255]),
    (y * m.cell + 40) * 4, (y * m.cell + 100) * 4);
  copy(atlas, base, 0, 0);
  if (name === 'noAnchor') {
    m.actions[0].frames.push(5);
    for (let y = 87; y < 96; ++y) base.data.fill(0, (y * m.cell + 66) * 4, (y * m.cell + 75) * 4);
    copy(atlas, base, m.cell * 2, m.cell);
  }
  files['atlas.png'] = encode(atlas);
  m.sha256['atlas.png'] = createHash('sha256').update(files['atlas.png']).digest('hex');
  const dir = join(folder, name);
  mkdirSync(dir, { recursive: true });
  for (const file of ['atlas.png', 'portrait.png']) writeFileSync(join(dir, file), files[file]);
  writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m));
  const { data } = decode(files['atlas.png']);
  for (let i = 0; i < data.length; i += 4) {
    const red = data[i], alpha = data[i+3] / 255;
    data[i] = Math.round(data[i+2] * alpha);
    data[i+1] = Math.round(data[i+1] * alpha);
    data[i+2] = Math.round(red * alpha);
  }
  writeFileSync(join(folder, name + '.bgra'), data);
}
