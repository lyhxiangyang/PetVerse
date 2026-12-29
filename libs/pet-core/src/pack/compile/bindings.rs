//! Resolve every author reference once. A hidden default must pass exactly
//! the same checks as a binding that will actually be selected.
use super::*;
use crate::action::Fx;
use Event::*;
use serde_json::Value;
use std::collections::{BTreeMap, BTreeSet};

type Events = [Option<Binding>; Event::COUNT];

fn menu_character(c: char) -> bool {
    // Keep these short identifiers usable with traditional and rare Han
    // characters, including the supplementary ideographic planes.
    c.is_ascii_alphanumeric()
        || (c.is_alphabetic()
            && matches!(c, '\u{3400}'..='\u{4dbf}' | '\u{4e00}'..='\u{9fff}'
                | '\u{f900}'..='\u{faff}' | '\u{20000}'..='\u{3ffff}'))
}

pub(super) struct Compiled {
    pub events: Events,
    pub parts: Vec<Option<Binding>>,
    pub menu: Vec<MenuItem>,
    pub activities: Vec<Activity>,
    pub offer: Option<OfferTiming>,
}

// The same frame(s) may be drawn by independent clips. Roles attach to
// the resolved clip key, never to its spelling or to an atlas tile.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Role {
    Base,
    Motion,
    Show,
    Offer,
    Hit,
}

fn role(event: Event, clip: &Clip) -> Result<Role> {
    let (role, limit) = match event {
        Front => (Role::Base, 60000),
        Walk | Run | Hold | Fall | Rise | Glide | Peek | Climb | Hang | Rest | Stand | Land
        | LandEntry | LandPlaceLedge | LandCatchLedge | LandClimb | LandHard | LandGlide
        | LandSoft | LandThrow => (Role::Motion, 60000),
        Offer => (Role::Offer, 6000),
        Hit => (Role::Hit, 2000),
        Part => (Role::Show, 3000),
        RideLeft | RideRight | RideUp | RideDown | RideStop => (Role::Show, 600),
        DragSwing => (Role::Show, 1200),
        EchoFirst | EchoSecond | EchoThird => (Role::Show, 180),
        ReunionCalm | ReunionPlay | ChatOpen | ChatGreet | ChatAffection | ChatJoke
        | AnswerCozy | AnswerTidy | AnswerBreeze | AnswerSpark | AnswerLook | AnswerTap
        | AnswerGaze | AnswerRest | AnswerSurprise | AnswerHop | AnswerRoll | AnswerStretch => {
            (Role::Show, 2000)
        }
        // Cues reuse finite shows. Their on-screen duration is further
        // clipped by the motion engine, without changing the phase clock.
        DragCatch | DragUnhook | DragLift | DragWait | PlaceSide | PlaceTop | ThrowUp
        | ThrowLevel | ThrowDown | AirApex | AirCeiling | AirWallUp | AirWallDown | HangDrop
        | LedgeLost | LedgeBlocked | LedgeAdjust | TravelTurn | InviteTimeout | Pat | Hover
        | Manual | IdleLook | IdlePlay | IdleRest | IdleHop | IdleTidy | IdleStretch | IdleRoll
        | IdleWave | IdleSurprise => (Role::Show, 60000),
    };
    let loop_ok = match event {
        Front | Walk | Run => clip.looping,
        Hold | Fall | Rise | Glide | Peek | Climb | Hang | Rest | Stand => true,
        _ => !clip.looping,
    };
    check(
        loop_ok && clip.duration <= limit && (event != DragSwing || clip.duration >= 300),
        Error(-6, "incompatible event timing"),
    )?;
    check(
        (clip.gait.is_none() || matches!(event, Walk | Run))
            && (clip.step_frames.is_none() || event == Climb)
            && (clip.accept_window_ms.is_some() == (event == Offer)),
        Error(-6, "incompatible clip options"),
    )?;
    Ok(role)
}

struct Resolver<'a> {
    clips: &'a [Clip],
    ids: BTreeMap<&'a str, Key>,
    reactions: BTreeMap<&'a str, (Key, Fx)>,
    roles: Vec<Option<Role>>,
}

impl<'a> Resolver<'a> {
    fn new(m: &'a Object, clips: &'a [Clip]) -> Result<Self> {
        let mut ids = BTreeMap::new();
        for (i, c) in clips.iter().enumerate() {
            check(
                ids.insert(c.id.as_str(), i).is_none(),
                Error(-6, "duplicate action id"),
            )?;
        }
        let mut resolver = Self {
            clips,
            ids,
            reactions: BTreeMap::new(),
            roles: vec![None; clips.len()],
        };
        if let Some(reactions) = table(m, "reactions", 1024)? {
            for (name, value) in reactions {
                let reaction = obj(value, &["clip", "fx"])?;
                let key = resolver.clip(required(reaction, "clip")?)?;
                let fx = match choice(reaction, "fx", "none")? {
                    "none" => Fx::None,
                    "heart" => Fx::Heart,
                    "spark" => Fx::Spark,
                    _ => return Err(Error(-6, "unknown effect")),
                };
                if fx != Fx::None {
                    // A named effect is exclusively for confirmed touch,
                    // even if no current event uses this definition.
                    resolver.validate(Pat, key, fx)?;
                }
                resolver.reactions.insert(identifier(name)?, (key, fx));
            }
        }
        Ok(resolver)
    }

    fn clip(&self, value: &Value) -> Result<Key> {
        self.ids.get(string(value)?).copied().ok_or(REFERENCE)
    }

    fn reaction(&self, value: &Value) -> Result<(Key, Fx)> {
        self.reactions.get(string(value)?).copied().ok_or(REFERENCE)
    }

    fn validate(&mut self, event: Event, key: Key, fx: Fx) -> Result<()> {
        check(
            fx == Fx::None || matches!(event, Part | Pat),
            Error(-6, "effect requires touch"),
        )?;
        let assigned = role(event, &self.clips[key])?;
        check(
            self.roles[key].is_none_or(|r| r == assigned),
            Error(-6, "incompatible clip reuse"),
        )?;
        self.roles[key] = Some(assigned);
        Ok(())
    }

    fn resolve(&mut self, event: Event, value: &Value, kind: Capability) -> Result<Binding> {
        if kind == Capability::Default {
            check(
                !matches!(event, Front | Offer | Hit),
                Error(-6, "event requires direct binding"),
            )?;
        }
        let (clip, fx) = if kind == Capability::Direct && value.is_object() {
            self.reaction(required(obj(value, &["reaction"])?, "reaction")?)?
        } else {
            (self.clip(value)?, Fx::None)
        };
        self.validate(event, clip, fx)?;
        Ok(Binding { clip, fx, kind })
    }

    fn menu(&mut self, m: &Object, invite: bool) -> Result<Vec<MenuItem>> {
        let mut labels = BTreeSet::new();
        let mut menu = Vec::new();
        if invite {
            menu.push(MenuItem {
                label: None,
                target: MenuTarget::Invite,
            });
        }
        for item in optional(m, "manual", 128 - menu.len())? {
            let item = obj(item, &["name", "clip", "reaction"])?;
            let name = string(required(item, "name")?)?;
            check(
                (1..=8).contains(&name.chars().count())
                    && name.chars().all(menu_character)
                    && labels.insert(name),
                Error(-6, "invalid or duplicate menu name"),
            )?;
            let (key, fx) = match (item.get("clip"), item.get("reaction")) {
                (Some(v), None) => (self.clip(v)?, Fx::None),
                (None, Some(v)) => self.reaction(v)?,
                _ => return Err(Error(-6, "expected clip or reaction")),
            };
            self.validate(Manual, key, fx)?;
            menu.push(MenuItem {
                label: Some(name.into()),
                target: MenuTarget::Clip(key),
            });
        }
        Ok(menu)
    }

    fn validate_options(&self) -> Result<()> {
        // A shadowed default can legitimately supply its own gait. Role
        // checking already verifies every use, including that default.
        for (role, clip) in self.roles.iter().zip(self.clips) {
            check(
                role.is_some()
                    || (clip.gait.is_none()
                        && clip.step_frames.is_none()
                        && clip.accept_window_ms.is_none()),
                Error(-6, "unbound clip options"),
            )?;
        }
        Ok(())
    }
}

fn invitation(events: &Events, clips: &[Clip]) -> Result<Option<OfferTiming>> {
    match (events[Offer as usize], events[Hit as usize]) {
        (None, None) => Ok(None),
        (Some(offer), Some(hit)) => {
            let offer = &clips[offer.clip];
            let [open, close] = offer.accept_window_ms.ok_or(BAD)?;
            Ok(Some(OfferTiming {
                open,
                close,
                end: offer.duration,
                hit_end: clips[hit.clip].duration,
            }))
        }
        _ => Err(Error(-5, "incomplete invitation")),
    }
}

fn validate_dependencies(events: &Events) -> Result<()> {
    let has = |e: Event| events[e as usize].is_some();
    check(has(Front), Error(-5, "missing pose.base"))?;
    check(
        has(EchoFirst) == has(EchoSecond) && has(EchoSecond) == has(EchoThird),
        Error(-6, "incomplete echo"),
    )?;
    check(
        (!has(InviteTimeout) || has(Offer))
            && (!has(HangDrop) || has(Hang))
            && (!has(LandClimb) || has(Climb))
            && (!has(LandGlide) || has(Glide))
            && (!has(TravelTurn) || has(Walk) || has(Run)),
        Error(-5, "missing parent event"),
    )
}

fn activities(events: &Events) -> Result<Vec<Activity>> {
    use Category::*;
    // Preserve the original candidate order and weights. Omitted events
    // contribute no weight and consume no slots in the resulting pool.
    let mut seen = BTreeSet::new();
    let mut activities = Vec::new();
    for (event, category, base, divisors, delta, previous) in [
        (IdleLook, Idle, 32, [0, 0, 0], 0, true),
        (IdlePlay, Play, 10, [3, 6, 0], -12, true),
        (IdleRest, Rest, 14, [0, 0, 3], 20, true),
        (IdleHop, Play, 14, [8, 5, 0], -12, true),
        (IdleTidy, Idle, 20, [0, 0, 6], 0, false),
        (IdleStretch, Rest, 12, [0, 0, 4], 20, false),
        (IdleRoll, Play, 12, [5, 6, 0], -12, false),
        (IdleWave, Play, 12, [10, 4, 0], -12, false),
        (IdleSurprise, Idle, 20, [0, 0, 0], 0, false),
    ] {
        if let Some(Binding { clip, .. }) = events[event as usize] {
            check(seen.insert(clip), Error(-6, "duplicate idle clip"))?;
            activities.push(Activity {
                event,
                clip,
                category,
                base,
                divisors,
                delta,
                previous,
            });
        }
    }
    Ok(activities)
}

pub(super) fn compile(m: &Object, clips: &[Clip], names: &motion::Names) -> Result<Compiled> {
    let mut resolver = Resolver::new(m, clips)?;
    let mut events = [None; Event::COUNT];
    let mut parts = vec![None; names.len()];
    let max = Event::COUNT - 2 + MAX_PARTS;
    let direct = table(m, "events", max)?.ok_or(REFERENCE)?;
    // Resolve both sources, even when the first one wins.
    for (source, kind) in [
        (Some(direct), Capability::Direct),
        (table(m, "defaults", max)?, Capability::Default),
    ] {
        let Some(source) = source else { continue };
        for (name, value) in source {
            let (event, slot) = if let Some(part) = name.strip_prefix("touch.part.") {
                (Part, &mut parts[*names.get(part).ok_or(REFERENCE)?])
            } else {
                let event = Event::parse(name)
                    .filter(|e| !matches!(e, Part | Manual))
                    .ok_or(Error(-5, "unknown or aggregate event"))?;
                (event, &mut events[event as usize])
            };
            let binding = resolver.resolve(event, value, kind)?;
            slot.get_or_insert(binding);
        }
    }
    validate_dependencies(&events)?;
    let offer = invitation(&events, clips)?;
    let menu = resolver.menu(m, offer.is_some())?;
    resolver.validate_options()?;
    Ok(Compiled {
        events,
        parts,
        menu,
        activities: activities(&events)?,
        offer,
    })
}
