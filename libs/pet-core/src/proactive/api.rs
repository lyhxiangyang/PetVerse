//! Fixed-size C boundary. Both metadata paths are independent of scheduling.
use super::*;
use crate::{Handle, output, with_epoch, with_session};
use std::ffi::c_char;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct PvProactiveInput {
    pub token: u64,
    pub op: u32,
    pub gate: u32,
    pub flags: u32,
    pub hold: u32,
    pub idle: u32,
    pub reserved: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct PvProactiveState {
    pub token: u64,
    pub options: u32,
    pub saved_options: u32,
    pub flags: u32,
    pub phase: u32,
    pub line_id: u32,
    pub bubble: u32,
    pub kind: u32,
    pub remaining_ms: u32,
    pub next_ms: u32,
    pub missed: u32,
    pub interval_ms: u32,
    pub reserved: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct PvProactiveExample {
    pub line_id: u32,
    pub bubble: u32,
    pub kind: u32,
}

impl PvProactiveInput {
    pub(super) fn valid(&self) -> bool {
        (ENV..=CANCEL).contains(&self.op)
            && (self.token == 0) == matches!(self.op, ENV | POLL)
            && self.gate <= UNAVAILABLE
            && self.flags & !(READY | VISIBLE | CONTINUOUS) == 0
            && self.hold <= 15
            && self.idle <= BAD_SAMPLE
            && self.reserved == 0
    }

    pub(super) fn ready(&self) -> bool {
        self.flags & READY != 0 && matches!(self.gate, CLEAR | UNAVAILABLE)
    }
}

unsafe fn fill<T: Default>(
    ctx: Handle,
    out: *mut T,
    read: impl FnOnce(&mut Session) -> Result<T, i32>,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(T::default()) };
    if ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| match read(s) {
        Ok(value) => {
            unsafe { out.write(value) };
            0
        }
        Err(code) => code,
    })
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_proactive_api_version() -> u32 {
    2
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_proactive_state(ctx: Handle, out: *mut PvProactiveState) -> i32 {
    unsafe { fill(ctx, out, |s| Ok(s.proactive_state())) }
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_proactive_set(ctx: Handle, epoch: u64, options: u32) -> i32 {
    if options > 15 || (options != 0 && options & ON == 0) {
        return INVALID;
    }
    with_epoch(ctx, epoch, |s| s.proactive_set(options).err().unwrap_or(0))
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_proactive_event(
    ctx: Handle,
    input: *const PvProactiveInput,
    out: *mut PvProactiveState,
) -> i32 {
    unsafe {
        fill(ctx, out, |s| {
            let input = input.as_ref().filter(|i| i.valid()).ok_or(INVALID)?;
            s.proactive_event(*input)?;
            Ok(s.proactive_state())
        })
    }
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_proactive_preview(
    ctx: Handle,
    bubble: u32,
    line_id: u32,
    out: *mut PvProactiveExample,
) -> i32 {
    unsafe {
        fill(ctx, out, |s| {
            if (bubble == 0) == (line_id == 0) || bubble > 6 || line_id > 64 {
                return Err(INVALID);
            }
            if s.pet.is_none() {
                return Err(REJECTED);
            }
            let line = speech::lines()
                .iter()
                .find(|l| l.id == line_id || (l.example && l.bubble as u32 == bubble))
                .filter(|l| l.supported(&s.pack))
                .ok_or(REJECTED)?;
            Ok(PvProactiveExample {
                line_id: line.id,
                bubble: line.bubble as u32,
                kind: line.kind(),
            })
        })
    }
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_proactive_text(
    ctx: Handle,
    line_id: u32,
    field: u32,
    buf: *mut c_char,
    capacity: u32,
) -> u32 {
    if buf.is_null() || capacity == 0 {
        return 0;
    }
    unsafe { buf.write(0) };
    with_session(ctx, 0, |s| {
        let Some(line) = speech::lines()
            .iter()
            .find(|l| l.id == line_id)
            .filter(|l| s.pet.is_some() && l.supported(&s.pack))
        else {
            return 0;
        };
        let text = match (field, &line.invite) {
            (1, _) => &line.text,
            (2, Some(i)) => &i.accept,
            (3, Some(i)) => &i.later,
            (4, Some(i)) => &i.reply,
            _ => return 0,
        };
        unsafe { output(text, buf, capacity) }
    })
}
