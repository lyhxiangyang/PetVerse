//! Registration is local to a profile file. Only an already authorized
//! manifest can reach register(). Digest equality alone is not trust.
use rusqlite::{Connection, OptionalExtension, Result, params};

use super::{InstanceId, PackId, PackStamp, StoreError, ensure};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) struct Registered {
    pub stamp: PackStamp,
    revision: i64,
}

impl Registered {
    pub fn find(db: &Connection, pack_id: PackId) -> Result<Option<Self>> {
        db.query_one(
            "SELECT major,minor,patch,manifest_sha256,pack_rev FROM pack
             JOIN identity ON id=pack_id AND identity.kind=pack.kind
             WHERE pack_id=?1 AND pack.kind=1",
            [pack_id.as_str()],
            |r| {
                let version: [u32; 3] = [r.get(0)?, r.get(1)?, r.get(2)?];
                let revision = r.get(4)?;
                ensure(version.iter().all(|&v| v < 1_000_000) && revision > 0)?;
                Ok(Self {
                    stamp: PackStamp {
                        pack_id,
                        version,
                        manifest_sha256: r.get(3)?,
                    },
                    revision,
                })
            },
        )
        .optional()
    }
}

pub(super) fn register(db: &Connection, stamp: &PackStamp) -> Result<(), StoreError> {
    let id = stamp.pack_id.as_str();
    let [a, b, c] = stamp.version;
    match Registered::find(db, stamp.pack_id)? {
        None => {
            if !reserve(db, id, 1)? {
                return Err(StoreError::Conflict);
            }
            ensure(
                db.execute(
                    "INSERT INTO pack(pack_id,major,minor,patch,manifest_sha256)
                 VALUES (?1,?2,?3,?4,?5)",
                    params![id, a, b, c, stamp.manifest_sha256],
                )? == 1,
            )?;
        }
        Some(old) if old.stamp == *stamp => (),
        Some(old) if old.stamp.version < stamp.version => {
            let next = old.revision.checked_add(1).ok_or(StoreError::Conflict)?;
            ensure(
                db.execute(
                    "UPDATE pack SET major=?2,minor=?3,patch=?4,manifest_sha256=?5,pack_rev=?6
                 WHERE pack_id=?1 AND pack_rev=?7 AND manifest_sha256=?8",
                    params![
                        id,
                        a,
                        b,
                        c,
                        stamp.manifest_sha256,
                        next,
                        old.revision,
                        old.stamp.manifest_sha256
                    ],
                )? == 1,
            )?;
        }
        _ => return Err(StoreError::Conflict),
    }
    Ok(())
}

fn reserve(db: &Connection, id: &str, kind: i64) -> Result<bool> {
    Ok(db.execute(
        "INSERT INTO identity(id,kind) VALUES(?1,?2) ON CONFLICT(id) DO NOTHING",
        params![id, kind],
    )? == 1)
}

pub(super) fn allocate(
    db: &Connection,
    mut generate: impl FnMut() -> InstanceId,
) -> Result<InstanceId, StoreError> {
    for _ in 0..4 {
        let id = generate();
        if reserve(db, id.as_str(), 2)? {
            return Ok(id);
        }
    }
    Err(StoreError::Conflict)
}
