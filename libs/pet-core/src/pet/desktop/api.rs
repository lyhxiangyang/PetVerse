//! The handle owns all state. Input buffers never escape this call.
use super::*;
use crate::{Handle, Session, output, windows::MAX_WINDOWS, with_epoch, with_session};
use std::ffi::c_char;

pub(crate) const STATE: u32 = 1;
pub(crate) const ENABLE: u32 = 2;
pub(crate) const FIXTURE: u32 = 3;
pub(crate) const SAMPLE: u32 = 4;
pub(crate) const RESET: u32 = 5;
pub(crate) const SET: u32 = 6;
pub(crate) const TALK: u32 = 7;
pub(crate) const FIRST: u32 = 8;
pub(crate) const SECOND: u32 = 9;
pub(crate) const DISMISS: u32 = 10;
pub(crate) const EXPLORE: u32 = 11;
pub(crate) const CORRECT: u32 = 12;
pub(crate) const FORGET: u32 = 13;
pub(crate) const FRESH: u32 = 1;
pub(crate) const READY: u32 = 2;
pub(crate) const RISK: u32 = 4;
pub(crate) const PRECISE: u32 = 8;
pub(crate) const TYPING: u32 = 16;
pub(crate) const PAUSE: u32 = 32;
pub(crate) const BEAT: u32 = 64;
pub(crate) const IME: u32 = 128;
pub(crate) const SECURE: u32 = 256;
pub(crate) const MINIMIZED: u32 = 512;
pub(crate) const CLOSED: u32 = 1024;
pub(crate) const ENABLED: u32 = 1;
pub(crate) const SAFE: u32 = 2;
pub(crate) const EXACT: u32 = 4;
pub(crate) const HIDE: u32 = 8;
pub(crate) const DIRTY: u32 = 32;
pub(crate) const AVOID: u32 = 4;
pub(crate) const ITEM_NAME: u32 = 4;

pub(crate) const TRIPS: u32 = 8;
pub(crate) const PENDING: u32 = 128;
pub(crate) const AWAY: u32 = 9;
pub(crate) const RETURN: u32 = 10;
pub(crate) const GIFT: u32 = 11;
pub(crate) const KEEP: u32 = 12;
pub(crate) const TRIP: u32 = 16;
pub(crate) const ENV: u32 = 4;
pub(crate) const REACT: u32 = 6;
pub(crate) const MOVE: u32 = 8;
pub(crate) const STOP: u32 = 9;
pub(crate) const SHRINK: u32 = 10;
pub(crate) const GONE: u32 = 11;
pub(crate) const SWITCH: u32 = 12;
pub(crate) const CORNER: u32 = 13;
pub(crate) const STROKE: u32 = 14;
pub(crate) const REPEAT: u32 = 15;
pub(crate) const SPACE: u32 = 18;
pub(crate) const CLOSE: u32 = 19;
pub(crate) const CHOICES: u32 = 16;
pub(crate) const CONTEXT: u32 = 64;
pub(crate) const QUESTION: u32 = 7;
pub(crate) const REPLY: u32 = 8;
pub(crate) const LINE: u32 = 1;
pub(crate) const LABEL_A: u32 = 2;
pub(crate) const LABEL_B: u32 = 3;
pub(crate) const DAILY: u32 = 2;
pub(crate) const ACTIVITY: u32 = 5;
pub(crate) const TIDY: u32 = 3;
pub(crate) const STUDY: u32 = 4;
pub(crate) const GAME: u32 = 5;
pub(crate) const NAP: u32 = 6;
pub(crate) const MISHAP: u32 = 7;
pub(crate) const QUIET: u32 = 1;
pub(crate) const LOOK: u32 = 1;
pub(crate) const WALK: u32 = 2;
pub(crate) const REST: u32 = 3;
pub(crate) const NEAR: u32 = 1;
pub(crate) const WRITING: u32 = 2;
#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub(crate) struct Input {
    pub token: u64,
    pub front: u64,
    pub flags: u32,
    pub age_ms: u32,
    pub gate: u32,
    pub arg: u32,
    pub editor: Rect,
    pub caret: Rect,
    pub candidate: Rect,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(crate) struct State {
    pub token: u64,
    pub options: u32,
    pub flags: u32,
    pub phase: u32,
    pub scene: u32,
    pub event: u32,
    pub next_ms: u32,
    pub left_ms: u32,
    pub bubble: u32,
    pub gift: u32,
    pub stars: u32,
    pub leaves: u32,
    pub letters: u32,
    pub calm: u32,
    pub play: u32,
    pub preference: u32,
    pub correction: u32,
    pub stage: u32,
    pub quiet_ms: u32,
    pub reserved0: u32,
    pub reserved1: u32,
}

impl Pet {
    fn desktop_state(&self) -> State {
        let d = &self.desktop;
        let mut state = State {
            options: d.record.options,
            ..State::default()
        };
        if !d.enabled {
            return state;
        }
        state.flags = ENABLED;
        if d.dirty {
            state.flags |= DIRTY;
        }
        if let Some(b) = d.current {
            state.phase = b.phase;
            state.scene = b.scene;
            state.stage = b.stage;
            state.left_ms = b.cue.end.saturating_sub(self.now) as u32;
        }
        if d.hidden {
            state.phase = AVOID;
            state.flags |= HIDE;
        }
        if d.safe(self) {
            state.flags |= SAFE;
            if d.exact {
                state.flags |= EXACT;
            }
        }
        if let Some(turn) = d.dialogue {
            turn.describe(&mut state);
        } else if self.card().is_some() {
            state.flags |= CONTEXT;
        }
        if !self.silent {
            state.next_ms = if d.until != 0 {
                d.until.saturating_sub(self.now + 250).max(1) as u32
            } else if d.hidden {
                500
            } else {
                0
            };
        }
        state.quiet_ms = self.routine.quiet_until.saturating_sub(self.now) as u32;
        self.trip_state(&mut state);
        state.event = self.display().event;
        state
    }
}

impl Session {
    fn desktop_op(&mut self, op: u32, i: Input, rows: &[PvWindow]) -> Result<State, i32> {
        if op == STATE {
            return Ok(self
                .pet
                .as_ref()
                .map_or_else(State::default, Pet::desktop_state));
        }
        if self.host.exited() {
            return Err(REJECTED);
        }
        let p = self.pet.as_mut().ok_or(REJECTED)?;
        if matches!(op, ENABLE | FIXTURE) {
            if p.desktop.enabled
                || (op == ENABLE && !self.store.is_single())
                || (op == FIXTURE && !self.store.is_preview())
            {
                return Err(REJECTED);
            }
            p.desktop.enabled = true;
            self.settle_trip();
        } else if !p.desktop.enabled {
            return Err(REJECTED);
        } else {
            match op {
                RESET => p.reset_desktop(),
                SAMPLE => {
                    if let Err(code) = i.validate(self.store.is_preview(), rows) {
                        p.reset_desktop();
                        return Err(code);
                    }
                    p.observe_desktop(i, rows, self.proactive.muted());
                    if !self.host.save_pending && !self.proactive.muted() {
                        let _ = p.explore(&mut self.store, true);
                    }
                }
                SET => {
                    if i.arg > 63 || i.arg & 48 == 32 {
                        return Err(INVALID);
                    }
                    let mut row = p.desktop.record;
                    row.options = i.arg;
                    if row.options & 16 == 0 {
                        row.calm = 0;
                        row.play = 0;
                        row.correction = 0;
                        row.anniversary = 0;
                    }
                    p.reset_desktop();
                    if row != p.desktop.record || p.desktop.dirty {
                        match self.store.save_desktop(row) {
                            Ok(saved) => {
                                p.desktop.record = saved;
                                p.desktop.dirty = false;
                            }
                            Err(_) => {
                                row.options &= p.desktop.record.options;
                                if row != p.desktop.record {
                                    p.desktop.record = row;
                                    p.desktop.dirty = true;
                                }
                                return Err(STORAGE);
                            }
                        }
                    }
                }
                TALK | FIRST | SECOND | DISMISS => {
                    p.converse(op, i.token)?;
                    if op != DISMISS {
                        self.contact(true);
                    }
                }
                EXPLORE => {
                    if self.proactive.muted() || self.host.save_pending {
                        return Err(REJECTED);
                    }
                    p.explore(&mut self.store, false)?;
                }
                CORRECT | FORGET => {
                    return Err(REJECTED);
                }
                _ => return Err(INVALID),
            }
        }
        self.check_speech();
        Ok(self.pet.as_ref().ok_or(REJECTED)?.desktop_state())
    }
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_desktop_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_desktop(
    ctx: Handle,
    epoch: u64,
    op: u32,
    input: *const Input,
    windows: *const PvWindow,
    count: u32,
    out: *mut State,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(State::default()) };
    with_epoch(ctx, epoch, |s| {
        let required = matches!(op, SAMPLE | SET | CORRECT | FIRST | SECOND | DISMISS);
        if required == input.is_null()
            || count as usize >= MAX_WINDOWS
            || (count == 0) != windows.is_null()
            || (op != SAMPLE && count != 0)
        {
            if op == SAMPLE {
                if let Some(p) = &mut s.pet {
                    p.reset_desktop();
                }
            }
            return INVALID;
        }
        // SAFETY: hosts provide disjoint initialized buffers of the declared length.
        let i = unsafe { input.as_ref() }.copied().unwrap_or_default();
        if op != SAMPLE
            && (i
                != (Input {
                    token: i.token,
                    arg: i.arg,
                    ..Default::default()
                })
                || (i.token != 0) != matches!(op, FIRST | SECOND | DISMISS)
                || (i.arg != 0 && !matches!(op, SET | CORRECT)))
        {
            return INVALID;
        }
        let rows = if count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(windows, count as usize) }
        };
        match s.desktop_op(op, i, rows) {
            Ok(state) => {
                unsafe { out.write(state) };
                0
            }
            Err(code) => code,
        }
    })
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_desktop_text(
    ctx: Handle,
    epoch: u64,
    token: u64,
    field: u32,
    index: u32,
    buf: *mut c_char,
    capacity: u32,
) -> u32 {
    if buf.is_null() || capacity == 0 {
        return 0;
    }
    unsafe { buf.write(0) };
    with_session(ctx, 0, |s| {
        if s.epoch != epoch || !s.pet.as_ref().is_some_and(|p| p.desktop.enabled) {
            return 0;
        }
        let text = match (token, field, index) {
            (0, ITEM_NAME, 1) => "小星星",
            (0, ITEM_NAME, 2) => "叶子",
            (0, ITEM_NAME, 3) => "折好的信",
            (_, LINE | LABEL_A | LABEL_B, 0) => match s
                .pet
                .as_ref()
                .and_then(|p| p.desktop.dialogue)
                .and_then(|t| t.text(token, field))
            {
                Some(text) => text,
                None => return 0,
            },
            _ => return 0,
        };
        unsafe { output(text, buf, capacity) }
    })
}
