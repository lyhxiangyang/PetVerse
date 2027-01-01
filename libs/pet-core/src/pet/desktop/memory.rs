//! Long-term observations use separate, revocable permission. No names,
//! dates of interaction, dialogue choices or input history are recorded.
use super::*;
use crate::pet::Origin;
use crate::{Session, store::Store};

impl DesktopRecord {
    fn forget(&mut self) {
        self.calm = 0;
        self.play = 0;
        self.correction = 0;
        self.anniversary = 0;
    }

    pub(super) fn preference(self) -> u32 {
        if self.options & MEMORY == 0 {
            return 0;
        }
        if self.correction != 0 {
            return self.correction;
        }
        if self.calm >= self.play + 3 {
            CALM
        } else if self.play >= self.calm + 3 {
            PLAY
        } else {
            0
        }
    }
}

impl Pet {
    pub(super) fn edit_memory(&mut self, store: &mut Store, op: u32, arg: u32) -> Result<(), i32> {
        let mut row = self.desktop.record;
        if op == SET {
            if arg > 63 || arg & SHARE != 0 && arg & MEMORY == 0 {
                return Err(INVALID);
            }
            // Display is an independent, second explicit grant.
            if arg & SHARE != 0 && row.options & MEMORY == 0 {
                return Err(REJECTED);
            }
            row.options = arg;
        } else if row.options & MEMORY == 0 {
            return Err(REJECTED);
        } else if op == CORRECT {
            if arg > PLAY {
                return Err(INVALID);
            }
            row.correction = arg;
        }
        if op == FORGET || row.options & MEMORY == 0 {
            row.forget();
            self.desktop.observe_after = 0;
        }
        if row == self.desktop.record && !self.desktop.dirty {
            return Ok(());
        }
        self.reset_desktop();
        match store.save_desktop(row) {
            Ok(saved) => {
                self.desktop.record = saved;
                self.desktop.dirty = false;
                Ok(())
            }
            Err(_) => {
                // Do not advertise a grant or a correction that did not
                // commit. Apply revocation and deletion before returning.
                if op == SET {
                    row.options &= self.desktop.record.options;
                }
                if op != CORRECT && row != self.desktop.record {
                    self.desktop.record = row;
                    self.desktop.dirty = true;
                }
                Err(STORAGE)
            }
        }
    }

    pub(super) fn memory_state(&self, s: &mut State) {
        let row = self.desktop.record;
        s.calm = row.calm;
        s.play = row.play;
        s.preference = row.preference();
        s.correction = row.correction;
        if matches!(self.mode, Mode::Show(_, _, Origin::Reunion)) {
            s.scene = BOND;
            s.phase = REUNION;
            s.left_ms = self.deadline().saturating_sub(self.now) as u32;
        }
    }

    pub(in crate::pet) fn preferred_reunion(&self) -> Option<Event> {
        if !self.desktop.enabled || self.desktop.exact || !self.desktop.safe(self) {
            return None;
        }
        let e = match self.desktop.record.preference() {
            CALM => Event::ReunionCalm,
            PLAY => Event::ReunionPlay,
            _ => return None,
        };
        self.has_motion(e).then_some(e)
    }

    pub(super) fn mark_anniversary(&mut self, store: &mut Store) {
        let d = &self.desktop;
        let mut row = d.record;
        let day = self.routine.life.days;
        if row.options & SHARE == 0
            || row.anniversary >= day
            || row.preference() == 0
            || !(matches!(day, 7 | 30 | 90) || day % 365 == 0)
            || d.busy()
            || d.exact
            || !d.safe(self)
            || !self.available_for_desktop()
            || d.dirty
            || row.gift != 0
            || self.now < d.env.quiet_until
        {
            return;
        }
        let e = if row.preference() == PLAY {
            Event::IdlePlay
        } else {
            Event::IdleWave
        };
        if !self.has_motion(e) {
            return;
        }
        row.anniversary = day;
        if let Ok(saved) = store.save_desktop(row) {
            self.desktop.record = saved;
            self.present_beat(BOND, ANNIVERSARY, 1, e, 3500);
        } else {
            self.desktop.save_after = self.now + 30_000;
        }
    }
}

impl Session {
    // A real completed tap or game is evidence, never a probe, a canceled
    // gesture, an unattended invitation, a previewed line or a timer tick.
    pub(crate) fn remember_interaction(&mut self, play: bool) {
        let Some(p) = &mut self.pet else {
            return;
        };
        let d = &p.desktop;
        if !d.enabled
            || d.record.options & MEMORY == 0
            || d.dirty
            || p.silent
            || p.profile.prefs.paused
            || self.proactive.muted()
            || p.now < d.observe_after
        {
            return;
        }
        let mut row = d.record;
        let (own, other) = if play {
            (&mut row.play, &mut row.calm)
        } else {
            (&mut row.calm, &mut row.play)
        };
        if *own < 20 {
            *own += 1;
        } else if *other != 0 {
            *other -= 1;
        } else {
            return;
        }
        if let Ok(saved) = self.store.save_desktop(row) {
            p.desktop.record = saved;
            p.desktop.observe_after = p.now + 5000;
        }
    }

    pub(crate) fn flush_desktop(&mut self) -> Result<(), i32> {
        if let Some(p) = &mut self.pet {
            let d = &mut p.desktop;
            if d.dirty {
                d.record = self.store.save_desktop(d.record).map_err(|_| STORAGE)?;
                d.dirty = false;
            }
        }
        Ok(())
    }
}
