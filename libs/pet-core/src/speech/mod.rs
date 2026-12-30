//! Framework copy is compiled into the library. A character pack contributes
//! only the presence of a validated, purpose-specific visual binding.
mod catalog;

use crate::{
    Handle, Session,
    action::{Capability, Event},
    output,
    pack::{MenuTarget, Pack},
    with_session,
};
use std::{borrow::Cow, ffi::c_char, sync::LazyLock};

pub(crate) const REPLIES_PER_CATEGORY: usize = 4;
const SOURCE: &str = include_str!("zh-CN.json");
static BOOK: LazyLock<catalog::Book> =
    LazyLock::new(|| catalog::read(SOURCE).expect("validated built-in speech catalogue"));

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub(crate) enum Bubble {
    Cloud = 1,
    Ears = 2,
    Night = 3,
    Note = 4,
    Burst = 5,
    Mist = 6,
}

#[derive(Debug)]
pub(crate) struct Reply {
    pub text: String,
    pub bubble: Bubble,
    pub event: Event,
}

/// Persisted topic order is independent of the six bubble styles.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(usize)]
pub(crate) enum Topic {
    Daily,
    Affection,
    Night,
    Secret,
    Surprise,
    Quiet,
    Break,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum When {
    Morning,
    Evening,
    Settled,
    Night,
    Break,
}

#[derive(Debug, Clone)]
pub(crate) struct Invite {
    pub accept: String,
    pub later: String,
    pub reply: String,
    pub event: Event,
}

#[derive(Debug, Clone)]
pub(crate) struct Line {
    pub id: u32,
    pub topic: Topic,
    pub bubble: Bubble,
    pub when: When,
    pub pose: Option<Event>,
    pub mind: Option<u32>,
    pub min_day: u32,
    pub text: String,
    pub invite: Option<Invite>,
    pub example: bool,
}

impl Line {
    pub fn supported(&self, pack: &Pack) -> bool {
        self.invite
            .as_ref()
            .is_none_or(|i| pack.binding(i.event).is_some())
    }
}

pub(crate) fn lines() -> &'static [Line] {
    &BOOK.lines
}

pub(crate) fn reply(category: u32, cursor: usize) -> Option<&'static Reply> {
    BOOK.replies.get(category as usize)?.get(cursor)
}

// The same guide is used for visual help and accessibility. Never interpolate
// the pack's names, menu strings, clip identifiers or the user's nickname.
fn guide(s: &Session, compact: bool) -> String {
    let fragments = if compact { &BOOK.compact } else { &BOOK.help };
    let mut text = String::new();
    for (event, fragment) in &fragments.steps {
        let visible = match event {
            // The generic Manual capability also includes the framework invite.
            Some(Event::Manual) => {
                s.store.is_preview()
                    && s.pack
                        .menu
                        .iter()
                        .any(|item| matches!(item.target, MenuTarget::Clip(_)))
            }
            Some(Event::Offer) => s.pack.offer.is_some(),
            Some(e) => matches!(
                s.pack.capability(*e),
                Capability::Direct | Capability::Default
            ),
            None => true,
        };
        if visible {
            text.push_str(fragment);
            // Only the two exact built-in manifests have authored guidance.
            if *event == Some(Event::Part)
                && s.pet.as_ref().is_some_and(|p| p.chain_enabled())
                && !s.pack.chains.is_empty()
                && crate::pack::is_bundled(s.pack.stamp())
            {
                if crate::pack::bundled().is_some_and(|star| star.stamp() == s.pack.stamp()) {
                    text.push_str(&fragments.star);
                } else {
                    text.push_str(&fragments.sprout);
                }
            }
        }
    }
    text.push_str(if s.store.is_preview() {
        &fragments.preview
    } else {
        &fragments.settings
    });
    text
}

fn text(s: &Session, field: u32, index: u32) -> Option<(Cow<'static, str>, u32)> {
    if field != 7 && index != 0 {
        return None;
    }
    let value = match field {
        1 => return Some((Cow::Borrowed(&BOOK.welcome), BOOK.welcome_bubble as u32)),
        2 | 8 => return Some((Cow::Owned(guide(s, field == 8)), 0)),
        3..=6 => &BOOK.labels[field as usize - 3],
        7 => BOOK.choices.get(index as usize)?,
        _ => return None,
    };
    Some((Cow::Borrowed(value), 0))
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_speech_text(
    ctx: Handle,
    field: u32,
    index: u32,
    buf: *mut c_char,
    capacity: u32,
    bubble_out: *mut u32,
) -> u32 {
    if buf.is_null() || capacity == 0 {
        return 0;
    }
    unsafe { buf.write(0) };
    if bubble_out.is_null() {
        return 0;
    }
    with_session(ctx, 0, |s| {
        let Some((copy, bubble)) = text(s, field, index) else {
            return 0;
        };
        let bytes = unsafe { output(&copy, buf, capacity) };
        if bytes > 0 {
            unsafe { bubble_out.write(bubble) };
        }
        bytes
    })
}

#[cfg(test)]
mod tests;
