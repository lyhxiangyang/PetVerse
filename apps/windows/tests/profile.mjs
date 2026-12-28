// Fictional 0.6 adoption. Use identical input bytes even on test machines
// without a second SQLite library. Production adoption has no seed override.
import { DatabaseSync } from 'node:sqlite';
import { join } from 'node:path';
import { rmSync } from 'node:fs';

const target = join(process.argv[2], 'test-profile.sqlite3');
const db = new DatabaseSync(':memory:');
db.exec(`
  PRAGMA page_size=1024;
  PRAGMA user_version=2;
  CREATE TABLE pet (
    slot INTEGER PRIMARY KEY CHECK(slot=1),
    pet_id TEXT NOT NULL UNIQUE,
    adopted_at INTEGER NOT NULL DEFAULT(unixepoch()),
    seed INTEGER NOT NULL DEFAULT(random()),
    nickname TEXT NOT NULL CHECK(length(nickname) BETWEEN 1 AND 24),
    mood INTEGER NOT NULL DEFAULT 65 CHECK(mood BETWEEN 0 AND 100),
    habit INTEGER NOT NULL DEFAULT 0 CHECK(habit BETWEEN 0 AND 20),
    paused INTEGER NOT NULL DEFAULT 0 CHECK(paused IN (0,1)),
    reduced INTEGER NOT NULL DEFAULT 0 CHECK(reduced IN (0,1)),
    size INTEGER NOT NULL DEFAULT 96 CHECK(size IN (96,104))
  ) STRICT;
  INSERT INTO pet (slot, pet_id, adopted_at, seed, nickname)
    VALUES (1, 'd78f859c-112c-4d78-89ee-bf4432da90c4', 1704067200, -42, '小星团');
`);
rmSync(target, { force: true });
db.prepare('VACUUM INTO ?').run(target);
db.close();
