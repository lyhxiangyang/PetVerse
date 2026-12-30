// The same declaration matrix can be submitted to pv_pack_create before
// testing the standalone JS reference validator.
import { authorBubble } from '../bubble-preview.mjs';
import { read } from '../native-pack.mjs';

export function* bubbleCases() {
  const author = authorBubble('bubbleOnly').manifest;
  const builtin = read('assets/starmoon/manifest.json');
  for (const schema of [6, 7]) {
    for (let mask = 0; mask < 4; mask++) {
      const m = structuredClone(author);
      m.schema = schema;
      if (!(mask & 1)) delete m.events['bubble.lift'];
      if (!(mask & 2)) delete m.events['bubble.pop'];
      yield ['schema ' + schema + ' mask ' + mask, m, mask === 0 || (schema === 7 && mask === 3)];
    }
  }
  for (const key of ['bubble.lift', 'bubble.pop']) {
    const other = key === 'bubble.lift' ? 'bubble.pop' : 'bubble.lift';
    const change = (label, mutate, ok = false, template = author) => {
      const m = structuredClone(template);
      const id = m.events[key];
      mutate(m, m.actions.find(a => a.id === id), id);
      return [key + ' ' + label, m, ok];
    };
    for (const entry of [null, 'missing', ['float'], { reaction: 'unknown' }]) {
      yield change('entry ' + JSON.stringify(entry), m => { m.events[key] = entry; });
    }
    yield change('reaction', (m, _, id) => { m.reactions = { spare: { clip: id, fx: 'none' } }; });
    yield change('reaction object', (m, _, id) => {
      m.reactions = { alias: { clip: id } };
      m.events[key] = { reaction: 'alias' };
    });
    yield change('shared', (m, _, id) => { m.events[other] = id; });
    yield change('manual', (m, _, id) => { m.manual = [{ name: '彩排', clip: id }]; });
    yield change('idle', (m, _, id) => { m.events['idle.rest'] = id; });
    yield change('default only', (m, _, id) => { m.defaults = { [key]: id }; delete m.events[key]; });
    yield change('hidden default', m => { m.defaults = { [key]: 'base' }; });
    yield change('unsupported name', m => { m.events['bubble.extra'] = 'base'; });
    yield change('wrong default', (m, _, id) => { m.defaults = { 'idle.look': id }; }, false, builtin);
    yield change('next variant', (m, _, id) => { m.events['idle.look'] = ['idle.look', id]; }, false, builtin);
    yield change('physical alias', (m, a) => {
      m.cellMap = [0, 1, 2, 3, 4, 5];
      m.cellMap[a.frames[1]] = a.frames[0];
    });
    yield change('first frame is reduced by default', (_, a) => { delete a.reduced; }, true);
    yield change('can reuse poses from another action', (m, a) => {
      a.frames = [0, 3];
      a.mirror = 'follow';
      a.loop = false;
    }, true);
    for (const [ms, ok] of [
      [[80, 220], true], [[1720, 80], true], [[80, 80, 140], true],
      [[79, 221], false], [[221, 79], false], [[80, 219], false], [[80, 1721], false], [[300], false],
    ]) {
      yield change('ms ' + ms, (_, a) => { a.frames = [1, 2, 0].slice(0, ms.length); a.ms = ms; }, ok);
    }
    for (const fps of [12, 13]) {
      yield change('fps ' + fps, (_, a) => { delete a.ms; a.fps = fps; a.frames = [1, 2, 3, 4]; }, fps === 12);
    }
    for (const option of [
      { loop: true }, { loop: 0 }, { mirror: 'never' }, { pose: 'front' }, { zones: 'front' },
      { autoJoin: { limit: 1, fps: 48 } }, { manualJoin: { limit: 1, fps: 48 } },
      { gait: {} }, { stepFrames: 2 }, { acceptWindowMs: [0, 150] },
    ]) yield change(JSON.stringify(option), (_, a) => Object.assign(a, option), false, builtin);
    for (const option of [
      { frames: [1, 1] }, { frames: [1, -1] }, { frames: [1, 6] }, { reduced: 6 }, { ms: [0, 301] },
      { ms: [300] }, { fps: 12 },
    ]) yield change(JSON.stringify(option), (_, a) => Object.assign(a, option));
  }
}
