//! Immutable, validated schema 6 and 7 data. All names and event indirections
//! except display strings disappear before the first frame.
mod compile;
mod json;
mod motion;
use crate::action::{Binding, Capability, Clip, Event, Key, OfferTiming};
use crate::store::{PackId, PackStamp};
use std::sync::{Arc, OnceLock};

pub(crate) const BUNDLED: &[u8] = include_bytes!("../../../../assets/starmoon/manifest.json");
pub(crate) const QINGYA: &[u8] = include_bytes!("../../../../assets/qingya/manifest.json");

// LOCAL and its original test fixtures deliberately keep the starmoon pack.
pub(crate) fn bundled() -> Option<Arc<Pack>> {
    static VALUE: OnceLock<Option<Arc<Pack>>> = OnceLock::new();
    VALUE
        .get_or_init(|| Pack::parse(BUNDLED).ok().map(Arc::new))
        .clone()
}

// Only the manifest is compiled in. No caller-supplied path or display name
// participates in authorization. Keep just the second pack's stamp here.
pub(crate) fn bundled_stamp(id: PackId) -> Option<PackStamp> {
    static SECOND: OnceLock<Option<PackStamp>> = OnceLock::new();
    if let Some(star) = bundled().filter(|p| p.stamp.pack_id == id) {
        return Some(star.stamp);
    }
    SECOND
        .get_or_init(|| Pack::parse(QINGYA).ok().map(|p| p.stamp))
        .filter(|stamp| stamp.pack_id == id)
}

pub(crate) fn is_bundled(stamp: &PackStamp) -> bool {
    bundled_stamp(stamp.pack_id) == Some(*stamp)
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

#[derive(Debug)]
pub(crate) struct Activity {
    pub event: Event,
    pub clip: Key,
    pub previous: bool,
}

#[derive(Clone, Copy, Debug)]
pub(crate) enum MenuTarget {
    Invite,
    Clip(Key),
}
#[derive(Debug)]
pub(crate) struct MenuItem {
    label: Option<String>,
    pub target: MenuTarget,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum Touch {
    Pat(Binding),
    Part(usize, Binding),
    Accept(u64),
}

#[derive(Debug, Clone, Copy)]
pub(crate) struct ChainRule {
    pub from: usize,
    pub to: usize,
    pub mark: u32,
    pub at: [f64; 2],
    pub event: Event,
}

#[derive(Debug)]
struct Zone {
    rect: [f64; 4],
    closed: [bool; 4],
    part: usize,
}
impl Zone {
    fn spans(&self, axis: usize, x: f64, flip: bool) -> bool {
        let (a, b) = (axis, axis + 2);
        let (lo, hi, l, r) = if flip {
            // Compare in display space. 1 - (1 - x) can miss an exact
            // inclusive edge, e.g. the authored right edge at 0.3.
            (
                1. - self.rect[b],
                1. - self.rect[a],
                self.closed[b],
                self.closed[a],
            )
        } else {
            (self.rect[a], self.rect[b], self.closed[a], self.closed[b])
        };
        (x > lo || (l && x == lo)) && (x < hi || (r && x == hi))
    }

    fn contains(&self, u: f64, v: f64, flip: bool) -> bool {
        self.spans(0, u, flip) && self.spans(1, v, false)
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
    strings: [String; 4],
    stamp: PackStamp,
    pub left: bool,
    pub cells: Vec<u32>,
    pub used: Vec<bool>,
    pub clips: Vec<Clip>,
    events: [Option<Binding>; Event::COUNT],
    pub path: Path,
    pub menu: Vec<MenuItem>,
    pub activities: Vec<Activity>,
    pub offer: Option<OfferTiming>,
    parts: Vec<Option<Binding>>,
    pub chains: Vec<ChainRule>,
    part_capability: Capability,
    zones: Vec<Vec<Zone>>,
}

impl Pack {
    pub fn text(&self, field: u32, index: u32) -> Option<&str> {
        let i = index as usize;
        Some(match field {
            1..=4 if i == 0 => &self.strings[field as usize - 1],
            7 => self.menu.get(i)?.label.as_deref()?,
            8 => &self.clips.get(i)?.id,
            _ => return None,
        })
    }

    pub fn default_name(&self) -> &str {
        &self.strings[3]
    }

    pub fn stamp(&self) -> &PackStamp {
        &self.stamp
    }

    /// Only a real binding authorizes an optional action. Part and Manual
    /// need their own parameter (hit test or menu index).
    pub fn binding(&self, event: Event) -> Option<Binding> {
        self.events[event as usize]
    }

    pub fn capability(&self, event: Event) -> Capability {
        use Event::*;
        if let Some(binding) = self.binding(event) {
            return binding.kind;
        }
        match event {
            Manual if !self.menu.is_empty() => Capability::Direct,
            Part => self.part_capability,
            Hold | Fall | Rise | Land => Capability::SafePose,
            _ if landing_variant(event) => Capability::SafePose,
            _ => Capability::None,
        }
    }

    pub fn base(&self) -> Key {
        self.binding(Event::Front)
            .expect("validated pose.base")
            .clip
    }

    /// Artwork only. The fallback grants no effect, region or permission.
    pub fn key(&self, event: Event) -> Key {
        self.binding(event)
            .or_else(|| match event {
                Event::Rise => self.binding(Event::Fall),
                _ if landing_variant(event) => self.binding(Event::Land),
                _ => None,
            })
            .map_or_else(|| self.base(), |b| b.clip)
    }

    pub fn touch(&self, set: u32, left: bool, u: f64, v: f64) -> Option<Touch> {
        if !(0.0..1.0).contains(&u) || !(0.0..1.0).contains(&v) {
            return None;
        }
        if let Some(i) = set.checked_sub(1) {
            // Schema 6 and packs without chains retain the original rounding.
            let flip = left && !self.chains.is_empty();
            let x = if left && !flip { 1. - u } else { u };
            if let Some(zone) = self
                .zones
                .get(i as usize)?
                .iter()
                .find(|r| r.contains(x, v, flip))
            {
                // An unbound part occludes later parts and the generic pat.
                return self.parts[zone.part].map(|b| Touch::Part(zone.part, b));
            }
        }
        self.binding(Event::Pat).map(Touch::Pat)
    }
}

fn landing_variant(event: Event) -> bool {
    use Event::*;
    matches!(
        event,
        LandEntry
            | LandPlaceLedge
            | LandCatchLedge
            | LandClimb
            | LandHard
            | LandGlide
            | LandSoft
            | LandThrow
    )
}
