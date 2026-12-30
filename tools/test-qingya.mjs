// The same executable and --self-test-pack route as the other external packs.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { decode, tile } from '../assets/tools/png.mjs';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { alpha, directory, ends, physical, readQingya, touch } from '../assets/tests/qingya.mjs';
import { checkBuiltinEvents } from './builtin-events.mjs';
import { bindings, bubbleKeys, checkPreview, fields, ledgeKeys, qingyaId, samples, speech } from './native-pack.mjs';
import { checkPackExit } from './pack-progress.mjs';

// A join covers the opening beats without delaying the underlying action clock.
function opening(path, from = 'front', to = 'front', join) {
  if (!path || !join || from === to) return [];
  const at = (a, b) => path.boundary?.find(p => p.pose === a && p.toward === b)?.at ?? path.poses[a];
  const start = at(from, to), end = at(to, from), count = Math.abs(end - start);
  const n = Math.min(count, join.limit);
  const cut = path.cuts?.find(c => c.limit === n &&
    ((c.from === from && c.to === to) || (c.from === to && c.to === from)));
  return Array.from({ length: n }, (_, i) => {
    const offset = Math.floor(((i + 1) * (count + 1) + Math.floor(n / 2)) / (n + 1));
    const index = cut ? cut.indices[cut.from === from ? i : n - 1 - i] :
      start < end ? start + offset - 1 : start - offset;
    return path.path[index];
  });
}

function replay({ m, event }, action, pat, manual, reduced) {
  const base = event('pose.base'), stops = ends(action);
  const duration = pat ? 700 : stops.at(-1);
  const join = pat ? { limit: 2, fps: 48 } : manual && action.manualJoin;
  const lead = opening(m.transitions, base.pose, action.pose, join);
  const back = opening(m.transitions, action.pose, base.pose, { limit: 4 });
  return samples.map(t => {
    const done = t >= duration, clip = done ? base : action, age = done ? t - duration : t;
    const boundaries = done ? ends(base) : stops;
    const i = boundaries.findIndex(end => age < end);
    // A fresh base pose with autonomous clips has its first decision at 3000 ms.
    let logical = clip.frames.at(i), next = done ? 3000 - t : duration - t;
    if (reduced) {
      logical = clip.reduced ?? clip.frames[0];
      next = done ? 0 : Math.min(next, 250);
    } else {
      if (i >= 0 && clip.frames.some(f => f !== clip.frames[0])) next = Math.min(next, boundaries[i] - age);
      const transition = done ? back : lead, fps = done ? 24 : join?.fps;
      const beat = transition.length ? Math.floor(age * fps / 1000) : 0;
      if (beat < transition.length) {
        logical = transition[beat];
        next = Math.min(next, Math.ceil((beat + 1) * 1000 / fps) - age);
      }
    }
    return { id: clip.id, tile: physical(m, logical), next };
  });
}

export function checkQingyaReport(report, mac, pack = readQingya()) {
  assert.equal(pack.m.packId, qingyaId, '晴芽 packId');
  checkBuiltinEvents(pack.m);
  checkReplay(report, mac, pack);
}

function checkReplay(report, mac, pack) {
  const { m, atlas, event, manual } = pack;
  checkPreview(report, m, '晴芽 ');
  const base = event('pose.base'), last = manual.at(-1);
  const first = tile(atlas, physical(m, base.frames[0]), m.cell);
  const flipped = m.facing !== 'left';
  fields(report, {
    menu: [speech().inviteLabel, ...m.manual.map(item => item.name)],
    end_clip: last.id, hold_tile: physical(m, event('drag.hold').frames[0]),
  }, '晴芽 ');
  if (mac) {
    fields(report, {
      schema: m.schema, version: m.version, menu_first_clips: manual.map(a => a.id),
      greet_clip: event('chat.greet').id, can_walk: true, can_run: true,
    }, '晴芽 ');
    const error = report.ledge_error_104_pt;
    assert.ok(Number.isFinite(error) && error >= 0 && error <= 1e-6, '晴芽 ledge_error_104_pt');
  } else {
    fields(report, { speech_queries: 0 }, '晴芽 ');
  }
  function check(key, u, v) {
    const menu = u === undefined;
    if (mac) fields(report, { [key + '_flipped']: key === 'turned_zone' ? !flipped : flipped }, '晴芽 ');
    if (!menu) assert.ok(alpha(first, u, v) >= 128, '晴芽 ' + key + ' alpha');
    const binding = menu ? null : touch(m.zones[base.zones], u, v);
    const action = menu ? last : event(binding);
    const trace = replay(pack, action, binding === 'touch.pat', menu, key === 'reduced');
    fields(report, { [key + '_tiles']: trace.map(f => f.tile) }, '晴芽 ');
    if (mac || key !== 'reduced') fields(report, { [key + '_clip']: action.id }, '晴芽 ');
    if (mac) fields(report, {
      [key + '_clips']: trace.map(f => f.id), [key + '_next_ms']: trace.map(f => f.next),
    }, '晴芽 ');
  }
  check('menu');
  check('reduced');
  check('face', .43, .42);
  check('zone', .32, .72);
  if (mac) {
    check('turned_zone', .32, .72);
    check('opposite', .68, .72);
  }
}

// A second author uses the same art and interactions with independent clip
// names, reordered actions and variants, and no optional pointing gesture.
export function qingyaVariant(original) {
  const m = structuredClone(original);
  m.packId = 'a97dc731-c539-40fe-a690-3f28903f1fb1';
  m.displayName = m.defaultName = '小雨';
  for (const [i, key] of [...ledgeKeys, ...bubbleKeys].entries()) {
    const clip = m.actions.find(a => a.id === m.events[key]);
    clip.id = m.events[key] = 'rainy.' + i;
  }
  delete m.events['cross.point'];
  for (const key of ['idle.play', 'idle.wave']) m.events[key].reverse();
  m.actions.reverse();
  return m;
}

function runPreview(exe, run, input, pack, stage) {
  const out = mkdtempSync(join(tmpdir(), 'petverse-qingya-'));
  try {
    const started = performance.now();
    const result = run(exe, ['--self-test-pack', input, out], {
      cwd: out, encoding: 'utf8', timeout: 90_000, windowsHide: true,
      env: { ...process.env, PV_PACK_TRACE: '1' },
    });
    checkPackExit(result, stage, out, started);
    for (const [name, bytes] of Object.entries(pack.files)) {
      assert.ok(readRegular(join(input, name), 32).equals(bytes), stage + ' changed ' + name);
    }
    let report;
    try {
      report = JSON.parse(readRegular(join(out, 'report.json'), 1));
    } catch {
      assert.fail('晴芽 missing or invalid report.json');
    }
    checkReplay(report, process.platform === 'darwin', pack);
    for (const name of ['menu.png', 'face.png']) {
      const { data, width, height } = decode(readRegular(join(out, name), 1), false);
      assert.deepEqual([width, height], [96, 96], name);
      for (const i of [0, 95, 95 * 96, 96 * 96 - 1]) assert.equal(data[i * 4 + 3], 0, name);
      assert.ok(data.filter((a, i) => i % 4 === 3 && a >= 128).length >= 20 * 20, name);
    }
  } finally {
    rmSync(out, { recursive: true, force: true });
  }
}

export function testQingya(exe, run = spawnSync) {
  const pack = readQingya();
  checkBuiltinEvents(pack.m);
  runPreview(exe, run, directory, pack, 'qingya');
  const input = mkdtempSync(join(tmpdir(), 'petverse-rain-'));
  try {
    const m = qingyaVariant(pack.m);
    const files = { ...pack.files, 'manifest.json': Buffer.from(JSON.stringify(m)) };
    for (const [name, bytes] of Object.entries(files)) writeFileSync(join(input, name), bytes, { flag: 'wx' });
    runPreview(exe, run, input, { m, files, atlas: pack.atlas, ...bindings(m) }, 'rain');
  } finally {
    rmSync(input, { recursive: true, force: true });
  }
  return 'PASS  晴芽及换序无指向作者包的菜单、实体触摸、减弱动效、透明角与内存预览权限。';
}

if (import.meta.main ?? (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url)) {
  assert.equal(process.argv.length, 3, 'Usage: node tools/test-qingya.mjs <PetVerse executable>');
  console.log(testQingya(resolve(process.argv[2])));
}
