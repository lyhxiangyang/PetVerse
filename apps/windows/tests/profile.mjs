// Only the fixed-seed replay uses this resource. Normal adoption and the
// independent Windows SQLite tests create their own files via the real ABI.
import { DatabaseSync } from 'node:sqlite';
import { createHash } from 'node:crypto';
import { join } from 'node:path';
import { readFileSync, rmSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const root = fileURLToPath(new URL('../../../', import.meta.url));
const store = process.env.PV_STORE_SRC || join(root, 'libs/pet-core/src/store');
const assets = join(process.env.PV_EXCHANGE || join(root, 'assets'), 'starmoon');
const bytes = readFileSync(join(assets, 'manifest.json'));
const { schema, packId, version } = JSON.parse(bytes);
assert.equal(schema, 5);
assert.equal(packId, 'fb6c7cf4-b606-4283-8bf0-b0661dcdba05');
assert.equal(version, '0.10.0');
const target = join(process.argv[2], 'test-profile.sqlite3');
const db = new DatabaseSync(':memory:');
db.exec('PRAGMA foreign_keys=ON; PRAGMA page_size=1024; PRAGMA user_version=3;');
// Import the six exact CREATE statements. Refuse any schema drift instead
// of maintaining a second, possibly less restrictive copy in this client.
const sources = ['schema', 'life', 'proactive'].map(file =>
  readFileSync(join(store, file + '.rs'), 'utf8').replaceAll('\r\n', '\n')).join('\n');
for (const table of ['identity', 'pack', 'pet', 'pet_life', 'app_state', 'pet_proactive']) {
  const statement = sources.match(new RegExp('"(CREATE TABLE ' + table + ' [(][^"]+?[)] STRICT)"'));
  assert.ok(statement, 'Missing v3 schema for ' + table);
  db.exec(statement[1]);
}
const instance = '10000000-0000-4000-8000-000000000001';
db.prepare('INSERT INTO identity VALUES (?,1),(?,2)').run(packId, instance);
db.prepare('INSERT INTO pack (pack_id,major,minor,patch,manifest_sha256) VALUES (?,?,?,?,?)')
  .run(packId, ...version.split('.').map(Number), createHash('sha256').update(bytes).digest());
db.prepare('INSERT INTO pet (instance_id,pack_id,adopted_at,seed,nickname) VALUES (?,?,1704067200,-42,?)')
  .run(instance, packId, '小星团');
db.prepare('INSERT INTO pet_life VALUES (?,1,NULL,1,0,0,75,0,0,-42,0,0,0,0)').run(instance);
db.prepare('INSERT INTO pet_proactive VALUES (?,1,0,0,0,0,zeroblob(512),zeroblob(56),NULL)').run(instance);
db.prepare('INSERT INTO app_state VALUES (1,?,1)').run(instance);
assert.equal(db.prepare('PRAGMA foreign_key_check').all().length, 0);
rmSync(target, { force: true });
db.prepare('VACUUM INTO ?').run(target);
db.close();
