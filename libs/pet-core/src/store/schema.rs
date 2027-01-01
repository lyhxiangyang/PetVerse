//! A new file is initialized once, before it is published. Existing files
//! are never migrated, repaired or treated as empty on an open error.
use std::{fs, path::Path, time::Duration};

use rusqlite::{Connection, OpenFlags, Result, TransactionBehavior};
use uuid::Uuid;

use super::{InstanceId, Mode, PackId, StoreError, desktop, ensure, life, proactive};

const VERSION: i64 = 5;

// Both formats share the v5 tables. Publish the mode marker atomically with
// the schema so a racing LOCAL client cannot claim a new SINGLE database.
fn application_id(mode: Mode) -> i32 {
    if mode == Mode::Single {
        i32::from_be_bytes(*b"PV18")
    } else {
        0
    }
}

// A single primary key covers both namespaces. The composite FKs prove the
// kind of every reference without triggers or a uniqueness race across tables.
const IDENTITY: &str = "CREATE TABLE identity (
    id TEXT PRIMARY KEY CHECK (
        length(id)=36 AND length(CAST(id AS BLOB))=36 AND
        substr(id,9,1)='-' AND substr(id,14,1)='-' AND substr(id,19,1)='-' AND substr(id,24,1)='-' AND
        length(replace(id,'-',''))=32 AND replace(id,'-','') NOT GLOB '*[^0-9a-f]*' AND
        substr(id,15,1)='4' AND substr(id,20,1) IN ('8','9','a','b')),
    kind INTEGER NOT NULL CHECK(kind IN (1,2)),
    UNIQUE(id,kind)
) STRICT";

const PACK: &str = "CREATE TABLE pack (
    pack_id TEXT PRIMARY KEY,
    kind INTEGER NOT NULL DEFAULT 1 CHECK(kind=1),
    major INTEGER NOT NULL CHECK(major BETWEEN 0 AND 999999),
    minor INTEGER NOT NULL CHECK(minor BETWEEN 0 AND 999999),
    patch INTEGER NOT NULL CHECK(patch BETWEEN 0 AND 999999),
    manifest_sha256 BLOB NOT NULL CHECK(length(manifest_sha256)=32),
    pack_rev INTEGER NOT NULL DEFAULT 1 CHECK(pack_rev>0),
    FOREIGN KEY(pack_id,kind) REFERENCES identity(id,kind)
) STRICT";

const PET: &str = "CREATE TABLE pet (
    instance_id TEXT PRIMARY KEY,
    kind INTEGER NOT NULL DEFAULT 2 CHECK(kind=2),
    pack_id TEXT NOT NULL REFERENCES pack(pack_id),
    adopted_at INTEGER NOT NULL CHECK(adopted_at BETWEEN 1 AND 253402300799),
    seed INTEGER NOT NULL DEFAULT (random()),
    trait_version INTEGER NOT NULL DEFAULT 1 CHECK(trait_version=1),
    nickname TEXT NOT NULL CHECK(length(nickname) BETWEEN 1 AND 24),
    mood INTEGER NOT NULL DEFAULT 65 CHECK(mood BETWEEN 0 AND 100),
    habit INTEGER NOT NULL DEFAULT 0 CHECK(habit BETWEEN 0 AND 20),
    paused INTEGER NOT NULL DEFAULT 0 CHECK(paused IN (0,1)),
    reduced INTEGER NOT NULL DEFAULT 0 CHECK(reduced IN (0,1)),
    size INTEGER NOT NULL DEFAULT 96 CHECK(size IN (96,104)),
    profile_rev INTEGER NOT NULL DEFAULT 0 CHECK(profile_rev>=0),
    life_rev INTEGER NOT NULL DEFAULT 0 CHECK(life_rev>=0),
    FOREIGN KEY(instance_id,kind) REFERENCES identity(id,kind)
) STRICT";

const STATE: &str = "CREATE TABLE app_state (
    singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    active_instance_id TEXT REFERENCES pet(instance_id),
    epoch INTEGER NOT NULL CHECK(
        (active_instance_id IS NULL AND epoch=0) OR
        (active_instance_id IS NOT NULL AND epoch>0))
) STRICT";

type Table = (&'static str, &'static str, i64);
const CORE: [Table; 6] = [
    ("identity", IDENTITY, 2),
    ("pack", PACK, 7),
    ("pet", PET, 14),
    ("pet_life", life::CREATE, 28),
    ("pet_desktop", desktop::CREATE, 12),
    ("app_state", STATE, 3),
];
const SPEECH: Table = ("pet_proactive", proactive::CREATE, 9);

fn configure(db: &Connection) -> Result<()> {
    db.busy_timeout(Duration::ZERO)?;
    db.pragma_update(None, "foreign_keys", true)?;
    ensure(db.pragma_query_value(None, "foreign_keys", |r| r.get(0))?)
}

fn initialize(db: &mut Connection, mode: Mode) -> Result<()> {
    let tx = db.transaction_with_behavior(TransactionBehavior::Immediate)?;
    for (_, ddl, _) in CORE.into_iter().chain([SPEECH]) {
        tx.execute_batch(ddl)?;
    }
    tx.execute_batch("INSERT INTO app_state VALUES(1,NULL,0)")?;
    tx.pragma_update(None, "user_version", VERSION)?;
    tx.pragma_update(None, "application_id", application_id(mode))?;
    tx.commit()
}

// Never request URI interpretation or CREATE on an existing profile.
fn connect(path: &Path, access: OpenFlags) -> Result<Connection> {
    let db = Connection::open_with_flags(path, access | OpenFlags::SQLITE_OPEN_NO_MUTEX)?;
    configure(&db)?;
    Ok(db)
}

fn publish(path: &Path, mode: Mode) -> Result<(), StoreError> {
    let tmp = path.with_file_name(format!(".petverse-{}.tmp", Uuid::new_v4()));
    fs::File::create_new(&tmp).map_err(|_| StoreError::Storage)?;
    let result = (|| {
        let mut db = connect(&tmp, OpenFlags::SQLITE_OPEN_READ_WRITE)?;
        initialize(&mut db, mode)?;
        db.close().map_err(|(_, e)| e)?;
        // A concurrent initializer may win. A hard link publishes the
        // complete closed file atomically and cannot overwrite the winner.
        match fs::hard_link(&tmp, path) {
            Ok(()) => Ok(()),
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => Ok(()),
            Err(_) => Err(StoreError::Storage),
        }
    })();
    let _ = fs::remove_file(tmp);
    result
}

fn profile_path(path: &str) -> Result<(&Path, bool), StoreError> {
    if path.trim().is_empty()
        || path == ":memory:"
        || path.ends_with(std::path::is_separator)
        || path.contains('\0')
        || path
            .get(..5)
            .is_some_and(|s| s.eq_ignore_ascii_case("file:"))
    {
        return Err(StoreError::Invalid);
    }
    let path = Path::new(path);
    if path.file_name().is_none() {
        return Err(StoreError::Invalid);
    }
    let exists = match fs::symlink_metadata(path) {
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => false,
        Ok(m) if m.is_file() && m.len() == 0 => return Err(StoreError::Corrupt),
        Ok(m) if m.is_file() => true,
        _ => return Err(StoreError::Storage),
    };
    Ok((path, exists))
}

pub(super) fn probe(path: &str) -> Result<Option<Connection>, StoreError> {
    let (path, exists) = profile_path(path)?;
    if !exists {
        return Ok(None);
    }
    Ok(Some(connect(path, OpenFlags::SQLITE_OPEN_READ_ONLY)?))
}

pub(super) fn open(path: &str, mode: Mode) -> Result<Connection, StoreError> {
    if path == ":memory:" && mode != Mode::Single {
        let mut db = Connection::open_in_memory()?;
        configure(&db)?;
        initialize(&mut db, mode)?;
        return Ok(db);
    }
    if mode == Mode::Preview {
        return Err(StoreError::Invalid);
    }
    let (path, exists) = profile_path(path)?;
    if !exists {
        publish(path, mode)?;
    }
    let db = connect(path, OpenFlags::SQLITE_OPEN_READ_WRITE)?;
    if db.is_readonly("main")? {
        return Err(StoreError::Storage);
    }
    Ok(db)
}

// Only the grammar used by the v5 templates is accepted. Ignore formatting
// *between* tokens, never inside a string, an identifier or a multi-byte
// operator. In particular the space in a GLOB pattern changes the check.
fn tokens(sql: &str) -> impl Iterator<Item = &[u8]> {
    let mut rest = sql.as_bytes();
    std::iter::from_fn(move || {
        rest = rest.trim_ascii_start();
        let n = match rest {
            [] => return None,
            [quote @ (b'\'' | b'"' | b'`'), ..] => {
                let mut i = 1;
                while i < rest.len() {
                    let close = rest[i] == *quote;
                    i += 1;
                    if close {
                        if rest.get(i) != Some(quote) {
                            break;
                        }
                        i += 1; // doubled delimiter
                    }
                }
                i
            }
            [b'<' | b'>' | b'=' | b'!', b'=', ..] | [b'<', b'>', ..] => 2,
            [b'a'..=b'z' | b'A'..=b'Z' | b'0'..=b'9' | b'_', ..] => rest
                .iter()
                .position(|b| !b.is_ascii_alphanumeric() && *b != b'_')
                .unwrap_or(rest.len()),
            _ => 1,
        };
        let (token, tail) = rest.split_at(n);
        rest = tail;
        Some(token)
    })
}

// Cross-check SQLite's effective primary key, foreign key columns and
// unique indexes. The token check also pins the referenced columns,
// types, DEFAULTs, CHECKs, nullability and composite key order.
fn keys_match(db: &Connection, table: &str) -> Result<bool> {
    let (primary, references, unique) = match table {
        "identity" => ("id", 0, 2),
        "pack" => ("pack_id", 2, 1),
        "pet" => ("instance_id", 3, 1),
        "pet_life" | "pet_proactive" | "pet_desktop" => ("instance_id", 1, 1),
        "app_state" => ("singleton", 1, 0),
        _ => return Ok(false),
    };
    db.prepare_cached(
        "SELECT
          (SELECT name FROM pragma_table_xinfo(?1,'main') WHERE pk=1 AND hidden=0) IS ?2
          AND (SELECT count(*) FROM pragma_foreign_key_list(?1,'main'))=?3
          AND (SELECT count(*) FROM pragma_index_list(?1,'main')
                 WHERE [unique]=1 AND partial=0)=?4",
    )?
    .query_one((table, primary, references, unique), |r| r.get(0))
}

// Verify the actual SQLite structure as well as the constraints. In
// particular a view, a trigger, or a second unique key on pack_id would
// defeat the per-instance write contract. A broken speech extension remains
// isolated from manual profile operations.
pub(super) fn inspect(db: &Connection, mode: Mode) -> Result<bool, StoreError> {
    let version: i64 = db.pragma_query_value(None, "user_version", |r| r.get(0))?;
    let marker: i32 = db.pragma_query_value(None, "application_id", |r| r.get(0))?;
    if version != VERSION || marker != application_id(mode) {
        return Err(StoreError::Version);
    }
    let mut seen = [false; CORE.len()];
    let mut speech_seen = false;
    let mut valid_speech = true;
    let mut stmt = db.prepare(
        "SELECT s.tbl_name,s.type,s.sql,t.strict,t.ncol
         FROM main.sqlite_schema s LEFT JOIN pragma_table_list t
         ON t.name=s.name AND t.schema='main' AND t.type='table'
         WHERE s.name NOT GLOB 'sqlite_*'",
    )?;
    let mut rows = stmt.query([])?;
    while let Some(r) = rows.next()? {
        let name: String = r.get(0)?;
        let speech = name.eq_ignore_ascii_case(SPEECH.0);
        let (found, (table, ddl, count)) = if speech {
            (&mut speech_seen, SPEECH)
        } else if let Some(i) = CORE.iter().position(|t| name.eq_ignore_ascii_case(t.0)) {
            (&mut seen[i], CORE[i])
        } else {
            continue;
        };
        let ok = !*found
            && r.get::<_, String>(1)? == "table"
            && r.get::<_, Option<i64>>(3)? == Some(1)
            && r.get::<_, i64>(4)? == count
            && tokens(&r.get::<_, String>(2)?).eq(tokens(ddl))
            && keys_match(db, table)?;
        if !ok {
            if speech {
                valid_speech = false;
            } else {
                return Err(StoreError::Corrupt);
            }
        }
        *found = true;
    }
    if !seen.into_iter().all(|v| v) {
        return Err(StoreError::Corrupt);
    }
    if mode == Mode::Single
        && db
            .prepare("SELECT 1 FROM pet LIMIT 1 OFFSET 1")?
            .exists([])?
    {
        return Err(StoreError::Conflict);
    }
    Ok(valid_speech
        && speech_seen
        && !db
            .prepare("PRAGMA foreign_key_check(pet_proactive)")?
            .exists([])?)
}

pub(super) fn check_links(db: &Connection) -> Result<()> {
    for table in ["pet", "pack", "pet_life", "pet_desktop", "app_state"] {
        ensure(
            !db.prepare(&format!("PRAGMA foreign_key_check({table})"))?
                .exists([])?,
        )?;
    }
    // Cross-check even inactive UUIDs. Registration and adoption are atomic,
    // so a bare reservation or a pack with no companion is never an empty DB.
    let mut ids = db.prepare(
        "SELECT i.id,i.kind,p.instance_id IS NOT NULL,k.pack_id IS NOT NULL
         FROM identity i LEFT JOIN pet p ON p.instance_id=i.id
                         LEFT JOIN pack k ON k.pack_id=i.id",
    )?;
    let mut rows = ids.query([])?;
    while let Some(r) = rows.next()? {
        let id: String = r.get(0)?;
        ensure(
            match (
                r.get::<_, i64>(1)?,
                r.get::<_, bool>(2)?,
                r.get::<_, bool>(3)?,
            ) {
                (1, false, true) => PackId::parse(&id).is_some(),
                (2, true, false) => InstanceId::parse(&id).is_some(),
                _ => false,
            },
        )?;
    }
    let mut invalid = db.prepare(
        "SELECT 1 FROM pack k LEFT JOIN pet p USING(pack_id) WHERE p.instance_id IS NULL
         UNION ALL
         SELECT 1 FROM pet p LEFT JOIN pet_life l USING(instance_id) LEFT JOIN pet_desktop d USING(instance_id) CROSS JOIN app_state s
         WHERE d.instance_id IS NULL OR l.instance_id IS NULL OR (p.instance_id IS NOT s.active_instance_id AND l.away<>1)
         LIMIT 1",
    )?;
    ensure(!invalid.exists([])?)
}
