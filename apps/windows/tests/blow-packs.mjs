// Share the author fixtures, then vary the length, roles and opening beats.
// A third directory holds only BGRA transport for the portable C++ stream.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode } from '../../../assets/tools/png.mjs';
import { authorBubble, bubbleStages } from '../../../tools/bubble-preview.mjs';

const [output, pixels] = process.argv.slice(2);
const extra = [
  'noBubble', 'lateSplit', 'shortBubble', 'longBubble', 'menuBubble', 'zoneBubble',
  'reactBubble', 'poseBubble', 'eventBubble',
];
if (pixels) mkdirSync(pixels, { recursive: true });
for (const name of [...bubbleStages, ...extra]) {
  const { manifest: m, files } = authorBubble(extra.includes(name) ? 'bubbleOnly' : name);
  const [,pop,lift] = m.actions;
  switch (name) {
    case 'noBubble':
      m.actions.length = 1;
      delete m.events['bubble.lift'];
      delete m.events['bubble.pop'];
      break;
    case 'lateSplit':
      // The same first two poses are legitimate if the paths then diverge.
      Object.assign(lift, {frames: [1,2,3], ms: [80,120,100]});
      Object.assign(pop, {frames: [1,2,4], ms: [80,120,100]});
      break;
    case 'shortBubble': lift.ms = [80,219]; break;
    case 'longBubble': pop.ms = [1721,80]; break;
    case 'menuBubble': m.manual = [{name:'水花', clip:pop.id}]; break;
    case 'zoneBubble':
      lift.zones = 'front';
      m.zones = {front:[{part:'face',rect:[.22,.28,.62,.54]}]};
      break;
    case 'reactBubble':
      m.actions[0].zones = 'front';
      m.zones = {front:[{part:'face',rect:[.22,.28,.62,.54]}]};
      m.reactions = {wink:{clip:lift.id,fx:'spark'}};
      m.events['touch.part.face'] = {reaction:'wink'};
      break;
    case 'poseBubble': m.events['pose.base'] = lift.id; break;
    case 'eventBubble': m.events['touch.pat'] = pop.id; break;
  }
  const dir = join(output, name);
  mkdirSync(dir, {recursive:true});
  writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m));
  for (const file of ['atlas.png','portrait.png']) {
    assert.equal(createHash('sha256').update(files[file]).digest('hex'), m.sha256[file]);
    writeFileSync(join(dir, file), files[file]);
  }
  if (pixels) {
    const {data} = decode(files['atlas.png']);
    for (let i = 0; i < data.length; i += 4) {
      const red = data[i], a = data[i+3] / 255;
      data[i] = Math.round(data[i+2] * a);
      data[i+1] = Math.round(data[i+1] * a);
      data[i+2] = Math.round(red * a);
    }
    writeFileSync(join(pixels, name + '.bgra'), data);
  }
}
console.log('Prepared', bubbleStages.length + extra.length, 'private bubble fixtures with verified hashes');
