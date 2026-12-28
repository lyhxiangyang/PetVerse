//! Immutable, validated schema 3 data. All names and event indirections
//! except display strings disappear before the first frame.
mod compile;
mod json;
mod motion;
use crate::action::{Clip, Event, Key};
pub(crate) use compile::proactive::{Line, Topic, When};
use std::sync::{Arc, OnceLock};

pub(crate) const BUNDLED: &[u8] = include_bytes!("../../../../assets/starmoon/manifest.json");
pub(crate) fn bundled() -> Option<Arc<Pack>> {
    static VALUE: OnceLock<Option<Arc<Pack>>> = OnceLock::new();
    VALUE
        .get_or_init(|| Pack::parse(BUNDLED).ok().map(Arc::new))
        .clone()
}

#[derive(Debug, Clone, Copy)]
pub(crate) struct Error(pub i32, pub &'static str);
const BAD: Error = Error(-6, "invalid field type, range or combination");
const LIMIT: Error = Error(-4, "resource or length limit");
const REFERENCE: Error = Error(-5, "unresolved action, event, pose or zone");
type Result<T> = std::result::Result<T, Error>;
fn check(ok: bool, e: Error) -> Result<()> {
    if ok { Ok(()) } else { Err(e) }
}

#[repr(C)]
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub(crate) struct PvPackInfo {
    pub schema: u32,
    pub cell: u32,
    pub columns: u32,
    pub rows: u32,
    pub baseline: u32,
    pub physical_count: u32,
    pub logical_count: u32,
    pub clip_count: u32,
    pub menu_count: u32,
    pub zone_count: u32,
    pub atlas_sha256: [u8; 32],
    pub portrait_sha256: [u8; 32],
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Category {
    Play,
    Rest,
    Idle,
}

#[derive(Debug)]
pub(crate) struct Activity {
    pub clip: Key,
    pub category: Category,
    pub base: u32,
    pub divisors: [u32; 3],
    pub delta: i32,
    pub previous: bool,
}

#[derive(Clone, Copy, Debug)]
pub(crate) enum MenuTarget {
    Invite,
    Clip(Key),
}
#[derive(Debug)]
pub(crate) struct MenuItem {
    label: String,
    pub target: MenuTarget,
    pub legacy: Option<u32>,
}

#[derive(Clone, Copy, Debug)]
pub(crate) enum ReplyMotion {
    Sit,
    Pat,
    Clip(Key),
}

/// Stable PV_BUBBLE_* values. The host owns fonts, colors and layout.
#[repr(u32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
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
    pub motion: ReplyMotion,
    pub bubble: Bubble,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum Touch {
    Pat,
    Region(Option<Key>),
    Accept(u64),
}

#[derive(Debug)]
struct Zone {
    rect: [f64; 4],
    closed: [bool; 4],
    touch: Touch,
}
impl Zone {
    fn contains(&self, u: f64, v: f64) -> bool {
        let [a, b, c, d] = self.rect;
        let [l, t, r, s] = self.closed;
        (u > a || (l && u == a))
            && (v > b || (t && v == b))
            && (u < c || (r && u == c))
            && (v < d || (s && v == d))
    }
}

#[derive(Default, Debug)]
pub(crate) struct Path {
    pub tiles: Vec<u32>,
    pub poses: Vec<usize>,
    pub boundary: Vec<(usize, usize, usize)>,
    pub cuts: Vec<Cut>,
    pub turn: Vec<usize>,
}
#[derive(Debug)]
pub(crate) struct Cut {
    pub from: usize,
    pub to: usize,
    pub indices: Vec<usize>,
}

#[derive(Debug)]
pub(crate) struct Pack {
    pub info: PvPackInfo,
    strings: [String; 9],
    pub left: bool,
    pub cells: Vec<u32>,
    pub used: Vec<bool>,
    pub clips: Vec<Clip>,
    events: [Option<Key>; Event::COUNT],
    pub path: Path,
    pub menu: Vec<MenuItem>,
    pub activities: Vec<Activity>,
    pub reunion: Option<[Key; 2]>,
    pub welcome_bubble: Bubble,
    pub replies: [Vec<Reply>; 3],
    pub proactive: Vec<Line>,
    zones: Vec<Vec<Zone>>,
}

impl Pack {
    pub fn text(&self, field: u32, index: u32) -> Option<&str> {
        let i = index as usize;
        Some(match field {
            1..=6 if i == 0 => &self.strings[field as usize - 1],
            7 => &self.menu.get(i)?.label,
            8 => &self.clips.get(i)?.id,
            9..=11 if i == 0 => &self.strings[field as usize - 3],
            _ => return None,
        })
    }

    pub fn default_name(&self) -> &str {
        &self.strings[3]
    }

    pub fn binding(&self, event: Event) -> Option<Key> {
        self.events[event as usize]
    }

    pub fn key(&self, event: Event) -> Key {
        use Event::*;
        self.binding(event)
            .or_else(|| match event {
                Run => self.binding(Walk),
                Rise | Glide => self.binding(Fall),
                _ => None,
            })
            .unwrap_or_else(|| self.binding(Front).expect("validated pose.sit"))
    }

    pub fn touch(&self, set: u32, left: bool, u: f64, v: f64) -> Touch {
        let x = if left { 1. - u } else { u };
        set.checked_sub(1)
            .and_then(|i| self.zones.get(i as usize))
            .and_then(|zones| zones.iter().find(|r| r.contains(x, v)))
            .map_or(Touch::Pat, |r| r.touch)
    }
}
