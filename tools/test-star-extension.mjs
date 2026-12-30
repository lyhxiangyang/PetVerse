import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { checkBuiltinEvents } from './builtin-events.mjs';
import { authorBubble, bubbleStages } from './bubble-preview.mjs';
import { authorChain, chainStages, checkChainPreview } from './chain-preview.mjs';
import { bindings, bubbleKeys, checkPreview, fields, ledgeKeys, read, samples, speech, starId } from './native-pack.mjs';
import { authorScene } from './ledge-preview.mjs';
import { checkPackExit } from './pack-progress.mjs';
import { testQingya } from './test-qingya.mjs';

const source = join(import.meta.dirname, '../assets/starmoon');
const sha256 = file => createHash('sha256').update(readFileSync(file)).digest('hex');
const wave = {
  id: 'h.wave', reduced: 140,
  frames: [135, 136, 137, 138, 139, 140, 139, 138, 139, 140, 139, 138, 137, 136, 135],
  ms: [75, 65, 60, 55, 60, 125, 65, 90, 65, 150, 65, 55, 60, 65, 75],
};

// The hosts report physical atlas cells at fixed offsets from the menu selection or confirmed tap.
function tiles({ frames, fps, ms }, cellMap) {
  const ends = [];
  for (const i of frames.keys()) {
    ends.push(ms ? (ends.at(-1) ?? 0) + ms[i] : Math.ceil((i + 1) * 1000 / fps));
  }
  return samples.map(t => cellMap[frames[ends.findIndex(end => t < end)]]);
}

function extend(original) {
  const m = structuredClone(original);
  m.actions.push(structuredClone(wave));
  m.events['touch.part.wave'] = wave.id;
  m.zones.front.push({ part: 'wave', rect: [0.29, 0.66, 0.35, 0.76] });
  m.manual.push({ name: '挥挥爪', clip: wave.id });
  return m;
}

// A new author can keep the same touch art and menu while providing only
// short hops, two play variants and no answer to the star invitations.
function variants(original) {
  const m = structuredClone(original);
  m.packId = '4c007f98-3612-45ea-82be-2f8e270a72c8';
  m.displayName = m.defaultName = '小跳';
  for (const key of ledgeKeys) delete m.events[key];
  for (const [i, key] of bubbleKeys.entries()) {
    const clip = m.actions.find(a => a.id === m.events[key]);
    clip.id = m.events[key] = 'breeze.' + i;
  }
  for (const phase of ['ready', 'up', 'down']) {
    delete m.events['roam.fly.' + phase];
    const key = 'roam.hop.' + phase;
    const action = m.actions.find(a => a.id === m.events[key]);
    action.id = m.events[key] = 'spring.' + phase;
  }
  delete m.events['answer.spark'];
  m.actions.push(structuredClone(wave));
  m.actions.reverse();
  m.events['idle.play'] = [m.events['idle.play'], wave.id];
  return m;
}

// A different identity and a single pose, without any chat, touch or answer
// bindings. Point directly at the same physical cell without a logical map.
function minimal(m) {
  const base = bindings(m).event('pose.base');
  const { schema, cell, columns, rows, baseline, sha256 } = m;
  return {
    schema, packId: 'fdf438e6-f6fa-4b49-8fc1-3de0fed70e15', version: '1.0.0',
    displayName: '单帧校验', defaultName: '单帧', cell, columns, rows, baseline, sha256,
    actions: [{ id: 'still', frames: [m.cellMap[base.frames[0]]], fps: 1, loop: true }],
    events: { 'pose.base': 'still' },
  };
}

// Mutate a single field of an accepted control and exercise the actual loader.
// Do not reject these in JavaScript before the host has seen them.
function invalidPacks(m, original) {
  const partialEcho = structuredClone(original);
  delete partialEcho.events['echo.third'];
  const shortSwing = structuredClone(original);
  shortSwing.actions.find(a => a.id === 'drag.swing').ms = [75, 40, 65, 119]; // 299 ms
  const binding = (key, value) => {
    const events = { ...original.events };
    if (value === undefined) delete events[key];
    else events[key] = value;
    return { ...original, events };
  };
  const change = (key, options) => ({
    ...original, actions: original.actions.map(a => a.id === original.events[key] ? { ...a, ...options } : a),
  });
  const ready = bindings(original).event('roam.fly.ready');
  return {
    welcome: { ...m, welcome: '替换欢迎' },
    style: { ...m, welcomeBubble: 'night' },
    replies: { ...m, replies: { greet: [{ text: '替换问候', bubble: 'note' }] } },
    proactive: { ...m, proactive: speech().proactive },
    permissions: { ...m, permissions: { idle: true, night: true } },
    autonomy: { ...m, autonomy: [{ clip: 'still', base: 10 }] },
    reward: { ...m, actions: [{ ...m.actions[0], reward: 100 }] },
    temperament: { ...m, temperament: { calm: 1, play: 2 } },
    instance: { ...m, instance_id: starId },
    hash: { ...m, sha256: { ...m.sha256, 'atlas.png': '0'.repeat(64) } },
    schema4: { ...m, schema: 4 },
    schema5: { ...m, schema: 5 },
    partialEcho, shortSwing,
    partialFly: binding('roam.fly.down'),
    partialHop: binding('roam.hop.up'),
    badReady: change('roam.fly.ready', { ms: ready.ms.with(0, ready.ms[0] - 1) }),
    finiteUp: change('roam.hop.up', { loop: false }),
    loopingDown: change('roam.fly.down', { loop: true }),
    longDown: change('roam.hop.down', { ms: [40, 1961] }),
    badReference: binding('roam.fly.up', 'missing'),
    duplicateIdle: binding('idle.look', ['idle.look', 'h.starplay']),
    idleObject: binding('idle.look', [{ reaction: 'love' }]),
    hiddenMotion: { ...original, defaults: { 'idle.look': 'land' } },
    partialHide: binding('ledge.reveal'),
    partialCross: binding('cross.air'),
    hiddenLedge: { ...original, defaults: { 'ledge.fish': 'ledge.fish' } },
    reusedLedge: binding('ledge.nap', 'ledge.fish'),
    aliasedLedge: change('ledge.balance', { frames: [0, 46] }),
    lateCross: change('cross.ready', { ms: [100, 321] }),
    loopingAir: change('cross.air', { loop: true }),
    shortBeat: change('corner.nest', { ms: [100, 39, 961] }),
  };
}

export function starCases() {
  const original = read(join(source, 'manifest.json'));
  assert.equal(original.packId, starId);
  checkBuiltinEvents(original);
  assert.equal(bindings(original).manual.length, 6);
  const single = minimal(original);
  return {
    valid: { original, wave: extend(original), minimal: single, variants: variants(original) },
    invalid: invalidPacks(single, original),
  };
}

// Also usable on unchanged native replay reports supplied for independent review.
export function checkStarReport(stage, report, mac = process.platform === 'darwin') {
  const author = stage === 'solo' || stage === 'bridge';
  const chain = stage === 'leftChain' || stage === 'repeatOnly';
  const bubble = stage === 'bubbleOnly';
  const m = chain ? authorChain(stage).manifest : author ? authorScene(stage).manifest :
    bubble ? authorBubble(stage).manifest : starCases().valid[stage];
  assert.ok(m, 'unknown replay');
  checkPreview(report, m, stage + ' ');
  if (mac) {
    fields(report, { schema: m.schema, version: m.version }, stage + ' ');
    const error = report.ledge_error_104_pt;
    assert.ok(Number.isFinite(error) && error >= 0 && error <= 1e-6, stage + ' ledge_error_104_pt');
  } else fields(report, { speech_queries: 0 }, stage + ' ');
  if (chain) return checkChainPreview(report, stage, mac);
  if (stage === 'minimal' || author || bubble) {
    fields(report, { menu: [], menu_clip: '', menu_tiles: [], reduced_tiles: [], hold_tile: m.actions[0].frames[0] },
      stage + ' ');
    return;
  }
  const { event, manual } = bindings(m);
  const sneeze = event('touch.part.face'), action = manual.at(-1);
  const original = stage !== 'wave';
  assert.equal(sneeze.id, 'h.sneeze');
  assert.equal(action.id, original ? sneeze.id : wave.id);
  const menuTiles = tiles(action, m.cellMap);
  // At (0.32, 0.72) the original pat starts with a transition from the seated pose.
  const patTiles = [212, 18, 18, 18, 18, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21].map(i => m.cellMap[i]);
  fields(report, {
    menu: [speech().inviteLabel, ...m.manual.map(item => item.name)],
    menu_clip: action.id, end_clip: action.id, menu_tiles: menuTiles,
    reduced_tiles: samples.map(() => m.cellMap[action.reduced]),
    face_clip: sneeze.id, face_tiles: tiles(sneeze, m.cellMap),
    zone_clip: original ? 'touch.pat' : wave.id, zone_tiles: original ? patTiles : menuTiles,
  }, stage + ' ');
}

export function testStarExtension(exe, run = spawnSync) {
  const temp = mkdtempSync(join(tmpdir(), 'petverse-star-'));
  try {
    const pack = join(temp, 'starmoon');
    mkdirSync(pack);
    for (const file of ['manifest.json', 'atlas.png', 'portrait.png']) {
      copyFileSync(join(source, file), join(pack, file));
    }
    const { valid, invalid } = starCases();
    const binaries = [exe];
    if (process.platform === 'win32') binaries.push(join(dirname(exe), 'pet_core.dll'));
    const before = binaries.map(sha256);
    const images = dir => ['atlas.png', 'portrait.png'].map(name => sha256(join(dir, name)));
    const expectedImages = m => [m.sha256['atlas.png'], m.sha256['portrait.png']];
    assert.deepEqual(images(pack), expectedImages(valid.original));

    function replay(stage, m, expected = 0, dir = pack) {
      const manifest = join(dir, 'manifest.json');
      // Preserve every byte of the shipped manifest for the control replay.
      if (stage !== 'original') writeFileSync(manifest, JSON.stringify(m));
      const digest = sha256(manifest);
      const out = join(temp, stage);
      const started = performance.now();
      const result = run(exe, ['--self-test-pack', dir, out], {
        cwd: temp, encoding: 'utf8', timeout: 90_000, windowsHide: true,
        env: { ...process.env, PV_PACK_TRACE: '1' },
      });
      checkPackExit(result, stage, out, started, expected);
      assert.deepEqual(binaries.map(sha256), before, stage + ' binary changed');
      assert.deepEqual(images(dir), expectedImages(dir === pack ? valid.original : m), stage + ' PNG changed');
      assert.equal(sha256(manifest), digest, stage + ' host changed manifest');
      const file = join(out, 'report.json');
      if (expected === 1) {
        assert.ok(!existsSync(file), stage + ' rejected pack produced a report');
        return;
      }
      let report;
      try {
        report = read(file);
      } catch {
        assert.fail(stage + ' missing or invalid report.json');
      }
      checkStarReport(stage, report);
    }

    for (const [stage, m] of Object.entries(valid)) replay(stage, m);
    for (const [stage, m] of Object.entries(invalid)) replay(stage, m, 1);
    for (const [author, stages, accepted] of [
      [authorScene, ['solo', 'bridge', 'sameArt', 'mirrorArt'], ['solo', 'bridge']],
      [authorChain, chainStages, ['leftChain', 'repeatOnly']],
      [authorBubble, bubbleStages, ['bubbleOnly']],
    ]) {
      for (const stage of stages) {
        const dir = join(temp, 'author-' + stage);
        mkdirSync(dir);
        const { manifest, files } = author(stage);
        for (const [name, bytes] of Object.entries(files)) writeFileSync(join(dir, name), bytes);
        replay(stage, manifest, accepted.includes(stage) ? 0 : 1, dir);
      }
    }
  } finally {
    rmSync(temp, { recursive: true, force: true });
  }
}

if (import.meta.main ?? (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url)) {
  assert.equal(process.argv.length, 3, 'Usage: node tools/test-star-extension.mjs <PetVerse executable>');
  testStarExtension(resolve(process.argv[2]));
  console.log('PASS  星月菜单 6 → 7，挥挥爪菜单与点区 15 次采样、减弱关键帧与脸部喷嚏通过。' +
    '原包、扩展、单帧、变体、独立钓星与无指向跨窗包共用框架问候。' +
    '左向同动作双部位、仅重复接龙与独立泡泡包通过。拒绝旧格式、缺拍、过短摇摆、飞跳配置错误、重复变体、注入、' +
    '错配图集、残组、同图与仅镜像两拍、错区、默认部位、普通或减弱底姿的透明锚点及难以区分的泡泡结局。');
  console.log(testQingya(resolve(process.argv[2])));
}
