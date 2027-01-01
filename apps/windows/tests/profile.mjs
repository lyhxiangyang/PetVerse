// Fictional, closed fixtures for deterministic replay only. Fresh adoption
// and reopen tests create their own files via the real SINGLE ABI.
import { DatabaseSync } from 'node:sqlite';
import { createHash } from 'node:crypto';
import { join } from 'node:path';
import { readFileSync, rmSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const root = fileURLToPath(new URL('../../../', import.meta.url));
const store = process.env.PV_STORE_SRC || join(root, 'libs/pet-core/src/store');
const assets = process.env.PV_EXCHANGE || join(root, 'assets');
const sources = ['schema', 'life', 'desktop', 'proactive'].map(file =>
  readFileSync(join(store, file + '.rs'), 'utf8').replaceAll('\r\n', '\n')).join('\n');
assert.match(sources, /const VERSION: i64 = 5;/);
assert.ok(sources.includes('i32::from_be_bytes(*b"PV18")'), 'missing SINGLE mode marker');
const tables = ['identity', 'pack', 'pet', 'pet_life', 'pet_desktop', 'app_state', 'pet_proactive'].map(table => {
  const statement = sources.match(new RegExp('"(CREATE TABLE ' + table + ' [(][^"]+?[)] STRICT)"'));
  assert.ok(statement, 'Missing v5 schema for ' + table);
  return statement[1];
});

function fixture(name, packId, version, digest, seed, energy, single, play = false) {
  const target = join(process.argv[2], name + '.sqlite3');
  const db = new DatabaseSync(':memory:');
  const instance = '10000000-0000-4000-8000-000000000001';
  db.exec('PRAGMA foreign_keys=ON; PRAGMA page_size=1024; PRAGMA user_version=5;');
  if (single) db.exec('PRAGMA application_id=0x50563138;');
  for (const statement of tables) db.exec(statement);
  db.prepare('INSERT INTO identity VALUES (?,1),(?,2)').run(packId, instance);
  db.prepare('INSERT INTO pack (pack_id,major,minor,patch,manifest_sha256) VALUES (?,?,?,?,?)')
    .run(packId, ...version.split('.').map(Number), digest);
  db.prepare('INSERT INTO pet (instance_id,pack_id,adopted_at,seed,nickname) VALUES (?,?,?,?,?)')
    .run(instance, packId, single ? 1672563600 : 1704067200, seed, '小星团');
  db.prepare(`INSERT INTO pet_life
    (instance_id,version,offset_min,days,last_seen_ms,away,energy,play_habit,mind,
     rng_state,mood_ms,rest_ms,quiet_left_ms,reward_left_ms)
    VALUES (?,1,NULL,1,0,0,?,0,0,?,0,0,0,0)`).run(instance, energy, seed);
  db.prepare('INSERT INTO pet_proactive VALUES (?,1,0,0,0,0,zeroblob(512),zeroblob(56),NULL)').run(instance);
  db.prepare('INSERT INTO pet_desktop(instance_id) VALUES (?)').run(instance);
  const desktop = db.prepare('SELECT * FROM pet_desktop').get();
  assert.deepEqual({ ...desktop }, {
    instance_id: instance, revision: 0, options: 15, gift: 0, due_ms: 0, stars: 0,
    leaves: 0, letters: 0, calm: 0, play: 0, correction: 0, anniversary: 0,
  });
  for (const invalid of ['options=32', 'calm=1', 'play=1', 'correction=1', 'anniversary=1',
    'gift=1', 'due_ms=1000', 'leaves=4294967296']) {
    assert.throws(() => db.exec('UPDATE pet_desktop SET ' + invalid), /CHECK constraint failed/);
  }
  db.prepare('INSERT INTO app_state VALUES (1,?,1)').run(instance);
  if (play) {
    // Initial traits for the shared public replay. Never set position, a
    // game, a deadline, a facing or any other session state.
    assert.equal(db.prepare('UPDATE pet SET mood=85,habit=12').run().changes, 1);
    assert.equal(db.prepare('UPDATE pet_life SET play_habit=12').run().changes, 1);
  }
  const life = db.prepare('SELECT * FROM pet_life').get();
  assert.equal(Object.keys(life).length, 28);
  assert.deepEqual(Object.values(life).slice(14), Array(14).fill(0));
  assert.deepEqual(Buffer.from(db.prepare('SELECT manifest_sha256 FROM pack').get().manifest_sha256), digest);
  assert.equal(db.prepare('PRAGMA foreign_key_check').all().length, 0);
  assert.equal(db.prepare('PRAGMA integrity_check').get().integrity_check, 'ok');
  rmSync(target, { force: true });
  db.prepare('VACUUM INTO ?').run(target);
  db.close();
  const bytes = readFileSync(target);
  assert.equal(bytes.readUInt32BE(60), 5);
  assert.equal(bytes.readUInt32BE(68), single ? 0x50563138 : 0);
}

for (const [folder, id, expected, sha] of [
  ['starmoon', 'fb6c7cf4-b606-4283-8bf0-b0661dcdba05', '0.14.0',
    'a4b8c6afb8da54dee33b2401c50eb6f7847e5bcae03216de0c285bf3e0978677'],
  ['qingya', '75e07656-3743-44e9-9d76-f0a1153be1d3', '1.6.0',
    '54ec92f5d02b6ed077aa0991de068b9301280a6b2397f1e3b99fd41f4e2276a2'],
]) {
  const bytes = readFileSync(join(assets, folder, 'manifest.json'));
  const { schema, packId, version } = JSON.parse(bytes);
  assert.deepEqual([schema, packId, version], [7, id, expected]);
  const digest = createHash('sha256').update(bytes).digest();
  assert.equal(digest.toString('hex'), sha, 'wrong bundled manifest ' + folder);
  if (folder === 'starmoon') fixture('test-profile', id, version, digest, -42, 75, false);
  for (const seed of [4, 19]) fixture(folder + '-' + seed, id, version, digest, seed, 75, true);
  fixture(folder + '-tired', id, version, digest, 19, 20, true);
  for (const seed of [4, 15])
    fixture(folder + '-play-' + seed, id, version, digest, seed, 90, true, true);
}
