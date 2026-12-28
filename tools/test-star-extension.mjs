import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { isDeepStrictEqual } from 'node:util';
import { checkPackExit } from './pack-progress.mjs';

assert.equal(process.argv.length, 3, 'Usage: node tools/test-star-extension.mjs <PetVerse executable>');
const exe = resolve(process.argv[2]);
const source = join(import.meta.dirname, '../assets/starmoon');
const read = file => JSON.parse(readFileSync(file, 'utf8'));
const sha256 = file => createHash('sha256').update(readFileSync(file)).digest('hex');
const samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400];
const wave = {
  id: 'hello.wave', reduced: 140,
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

const temp = mkdtempSync(join(tmpdir(), 'petverse-star-'));
try {
  const pack = join(temp, 'starmoon');
  mkdirSync(pack);
  for (const file of ['manifest.json', 'atlas.png', 'portrait.png']) {
    copyFileSync(join(source, file), join(pack, file));
  }
  const manifest = join(pack, 'manifest.json');
  const m = read(manifest);
  assert.equal(m.manual.length, 6);
  const sneeze = m.actions.find(a => a.id === 'h.sneeze');
  // At (0.32, 0.72) the original pat starts with a transition from the seated pose.
  const patTiles = [212, 18, 18, 18, 18, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21].map(i => m.cellMap[i]);
  const files = [exe, join(pack, 'atlas.png'), join(pack, 'portrait.png')];
  if (process.platform === 'win32') files.push(join(dirname(exe), 'pet_core.dll'));
  const before = files.map(sha256);

  function replay(stage, action) {
    const out = join(temp, stage);
    const started = performance.now();
    const result = spawnSync(exe, ['--self-test-pack', pack, out], {
      cwd: temp, encoding: 'utf8', timeout: 90_000, windowsHide: true,
      env: { ...process.env, PV_PACK_TRACE: '1' },
    });
    checkPackExit(result, stage, out, started);
    assert.deepEqual(files.map(sha256), before, `${stage} binary or PNG changed`);
    let report;
    try {
      report = read(join(out, 'report.json'));
    } catch {
      assert.fail(`${stage} missing or invalid report.json`);
    }
    const menuTiles = tiles(action, m.cellMap);
    const original = stage === 'original';
    const expected = {
      passed: true, id: 'H.starmoon', default_name: '星月', alpha_hit: true, corner_passthrough: true,
      welcome_bubble: original ? 1 : 3, greet_bubble: original ? 1 : 4,
      menu: m.manual.map(item => item.label), samples_ms: samples,
      menu_clip: action.id, end_clip: action.id, menu_tiles: menuTiles,
      reduced_tiles: samples.map(() => m.cellMap[action.reduced]),
      face_clip: sneeze.id, face_tiles: tiles(sneeze, m.cellMap),
      zone_clip: original ? 'touch.pat' : wave.id, zone_tiles: original ? patTiles : menuTiles,
    };
    for (const [key, value] of Object.entries(expected)) {
      assert.ok(isDeepStrictEqual(report?.[key], value), `${stage} ${key}`);
    }
    assert.ok(Number.isFinite(report.ledge_error_pt) && Math.abs(report.ledge_error_pt) <= 1e-6);
  }

  replay('original', sneeze);
  m.actions.push(wave);
  m.events['custom.wave'] = wave.id;
  m.zones.front.push({ event: 'custom.wave', rect: [0.29, 0.66, 0.35, 0.76] });
  m.manual.push({ label: '挥挥爪', event: 'custom.wave' });
  m.welcomeBubble = 'night';
  m.replies.greet[0] = { text: '{name}向你挥挥爪。', event: 'custom.wave', bubble: 'note' };
  m.autonomy.push({ event: 'custom.wave', base: 10 });
  writeFileSync(manifest, JSON.stringify(m));
  replay('wave', wave);
} finally {
  rmSync(temp, { recursive: true, force: true });
}
console.log(`PASS  星月菜单 6 → 7，「挥挥爪」菜单与点区 ${samples.length} 次采样一致，欢迎语和首句问候改用星夜和便笺，减弱动效与脸部喷嚏通过，程序和两张 PNG 摘要不变。`);
