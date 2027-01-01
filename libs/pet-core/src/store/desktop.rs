//! One revision for the whole local expedition, collection and preferences.
//! Never persist window geometry, editor state, input samples or dialogue.
use super::{InstanceId, Store, StoreError, ensure};
use rusqlite::{Connection, Error, Result, TransactionBehavior::Immediate, params};

pub(super) const CREATE: &str = "CREATE TABLE pet_desktop (
    instance_id TEXT PRIMARY KEY REFERENCES pet(instance_id),
    revision INTEGER NOT NULL DEFAULT 0 CHECK(revision>=0),
    options INTEGER NOT NULL DEFAULT 15 CHECK(options BETWEEN 0 AND 63 AND (options & 48)<>32),
    gift INTEGER NOT NULL DEFAULT 0 CHECK(gift BETWEEN 0 AND 3),
    due_ms INTEGER NOT NULL DEFAULT 0 CHECK(
        (gift=0 AND due_ms=0) OR (gift>0 AND due_ms BETWEEN 1000 AND 253402300799999)),
    stars INTEGER NOT NULL DEFAULT 0 CHECK(stars BETWEEN 0 AND 4294967295),
    leaves INTEGER NOT NULL DEFAULT 0 CHECK(leaves BETWEEN 0 AND 4294967295),
    letters INTEGER NOT NULL DEFAULT 0 CHECK(letters BETWEEN 0 AND 4294967295),
    calm INTEGER NOT NULL DEFAULT 0 CHECK(calm BETWEEN 0 AND 20),
    play INTEGER NOT NULL DEFAULT 0 CHECK(play BETWEEN 0 AND 20),
    correction INTEGER NOT NULL DEFAULT 0 CHECK(correction BETWEEN 0 AND 2),
    anniversary INTEGER NOT NULL DEFAULT 0 CHECK(anniversary BETWEEN 0 AND 4294967295),
    CHECK((options & 16)<>0 OR (calm=0 AND play=0 AND correction=0 AND anniversary=0))
) STRICT";

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(crate) struct DesktopRecord {
    pub revision: i64,
    pub options: u32,
    pub gift: u32,
    pub due_ms: i64,
    pub items: [u32; 3],
    pub calm: u32,
    pub play: u32,
    pub correction: u32,
    pub anniversary: u32,
}

impl Default for DesktopRecord {
    fn default() -> Self {
        Self {
            revision: 0,
            options: 15,
            gift: 0,
            due_ms: 0,
            items: [0; 3],
            calm: 0,
            play: 0,
            correction: 0,
            anniversary: 0,
        }
    }
}

impl DesktopRecord {
    pub(super) fn read(db: &Connection, id: InstanceId) -> Result<Self> {
        db.query_one(
            "SELECT revision,options,gift,due_ms,stars,leaves,letters,
            calm,play,correction,anniversary FROM pet_desktop WHERE instance_id=?1",
            [id.as_str()],
            |r| {
                let row = Self {
                    revision: r.get(0)?,
                    options: r.get(1)?,
                    gift: r.get(2)?,
                    due_ms: r.get(3)?,
                    items: [r.get(4)?, r.get(5)?, r.get(6)?],
                    calm: r.get(7)?,
                    play: r.get(8)?,
                    correction: r.get(9)?,
                    anniversary: r.get(10)?,
                };
                ensure(row.revision > 0 || row == Self::default())?;
                ensure(
                    row.options <= 63
                        && row.options & 48 != 32
                        && row.calm <= 20
                        && row.play <= 20
                        && row.correction <= 2
                        && (row.options & 16 != 0
                            || (row.calm, row.play, row.correction, row.anniversary)
                                == (0, 0, 0, 0)),
                )?;
                ensure(match row.gift {
                    0 => row.due_ms == 0,
                    1..=3 => {
                        (1000..=253_402_300_799_999).contains(&row.due_ms)
                            && row.items[(row.gift - 1) as usize] < u32::MAX
                    }
                    _ => false,
                })?;
                Ok(row)
            },
        )
    }
}

impl Store {
    // The caller is about to disclose remembered information. Recheck the
    // consent-bearing revision at delivery, never on animation or idle ticks.
    pub(crate) fn check_desktop(&self, record: DesktopRecord) -> Result<(), StoreError> {
        let tx = self.db.unchecked_transaction()?;
        let (row, _) = Self::bound(&tx, self.mode, self.active, self.expected.as_ref())?;
        if row.is_none_or(|r| r.desktop != record) {
            return Err(StoreError::Stale);
        }
        tx.commit()?;
        Ok(())
    }

    // Never advertise a new permission or reward before COMMIT. A stale
    // session must not undo another process's revocation or issue two gifts.
    pub(crate) fn save_desktop(
        &mut self,
        mut row: DesktopRecord,
    ) -> Result<DesktopRecord, StoreError> {
        let tx = self.db.transaction_with_behavior(Immediate)?;
        let old = self.expected.as_mut().ok_or(StoreError::Invalid)?;
        let (current, _) = Self::bound(&tx, self.mode, self.active, Some(old))?;
        let current = current.ok_or(StoreError::Stale)?.desktop;
        if current != old.desktop || row.revision != current.revision {
            return Err(StoreError::Stale);
        }
        row.revision = row.revision.checked_add(1).ok_or(Error::InvalidQuery)?;
        ensure(
            tx.execute(
                "UPDATE pet_desktop SET revision=?2, options=?3, gift=?4, due_ms=?5,
            stars=?6, leaves=?7, letters=?8, calm=?9, play=?10, correction=?11, anniversary=?12
            WHERE instance_id=?1 AND revision=?13",
                params![
                    old.id.as_str(),
                    row.revision,
                    row.options,
                    row.gift,
                    row.due_ms,
                    row.items[0],
                    row.items[1],
                    row.items[2],
                    row.calm,
                    row.play,
                    row.correction,
                    row.anniversary,
                    current.revision
                ],
            )? == 1,
        )?;
        ensure(DesktopRecord::read(&tx, old.id)? == row)?;
        tx.commit()?;
        old.desktop = row;
        Ok(row)
    }
}
