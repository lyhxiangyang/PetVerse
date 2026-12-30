mod bindings;
mod chains;

use super::{json::*, *};
use serde_json::Value;
use sha2::{Digest, Sha256};

fn digest(v: &Value) -> Result<[u8; 32]> {
    let s = string(v)?;
    check(
        s.len() == 64
            && s.bytes()
                .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b)),
        Error(-6, "invalid sha256"),
    )?;
    let mut bytes = [0; 32];
    for (index, b) in bytes.iter_mut().enumerate() {
        *b = u8::from_str_radix(&s[2 * index..2 * index + 2], 16).map_err(|_| BAD)?;
    }
    Ok(bytes)
}

fn layout(m: &Object, schema: u32) -> Result<(PvPackInfo, Vec<u32>)> {
    let cell = number(required(m, "cell")?, 16, 512)?;
    let columns = number(required(m, "columns")?, 1, 4096)?;
    let rows = number(required(m, "rows")?, 1, 4096)?;
    let baseline = number(required(m, "baseline")?, cell.div_ceil(2), cell)?;
    let physical_count = columns * rows;
    check(
        physical_count <= 4096
            && columns * cell <= 8192
            && rows * cell <= 8192
            && physical_count * cell * cell <= 16_777_216,
        LIMIT,
    )?;
    let cells: Vec<u32> = if let Some(map) = m.get("cellMap") {
        list(map, 1, 65536)?
            .iter()
            .map(|v| number(v, 0, physical_count - 1))
            .collect::<Result<_>>()?
    } else {
        (0..physical_count).collect()
    };
    let sha = obj(required(m, "sha256")?, &["atlas.png", "portrait.png"])?;
    let info = PvPackInfo {
        schema,
        cell,
        columns,
        rows,
        baseline,
        physical_count,
        logical_count: cells.len() as u32,
        atlas_sha256: digest(required(sha, "atlas.png")?)?,
        portrait_sha256: digest(required(sha, "portrait.png")?)?,
        ..PvPackInfo::default()
    };
    Ok((info, cells))
}

fn names(m: &Object) -> Result<[String; 4]> {
    let name = |key| {
        let s = text(string(required(m, key)?)?, 96)?;
        check(s.chars().count() <= 24, LIMIT)?;
        check(
            !s.chars().any(|c| {
                matches!(c, '{' | '}' | '\u{061c}' | '\u{200e}' | '\u{200f}'
            | '\u{2028}'..='\u{202e}' | '\u{2066}'..='\u{2069}')
            }),
            BAD,
        )?;
        Ok(s)
    };
    Ok([
        string(required(m, "packId")?)?.to_owned(),
        string(required(m, "version")?)?.to_owned(),
        name("displayName")?,
        name("defaultName")?,
    ])
}

const MAX_PARTS: usize = 128;

fn geometry<'a>(groups: &'a Object, parts: &mut motion::Names<'a>) -> Result<Vec<Vec<Zone>>> {
    let mut total = 0;
    let mut result = Vec::new();
    for rows in groups.values() {
        let mut group = Vec::new();
        for row in list(rows, 1, 64)? {
            total += 1;
            check(total <= 2048, LIMIT)?;
            let r = obj(row, &["part", "rect", "closed"])?;
            let name = string(required(r, "part")?)?;
            check(
                (1..=48).contains(&name.len())
                    && name.as_bytes()[0].is_ascii_lowercase()
                    && name.bytes().all(|b| {
                        b.is_ascii_lowercase() || b.is_ascii_digit() || b"-_".contains(&b)
                    }),
                Error(-6, "invalid part name"),
            )?;
            let next = parts.len();
            let part = *parts.entry(name).or_insert(next);
            check(parts.len() <= MAX_PARTS, LIMIT)?;
            let mut rect = [0.; 4];
            for (dst, x) in rect.iter_mut().zip(list(required(r, "rect")?, 4, 4)?) {
                *dst = x.as_f64().filter(|n| (0.0..=1.0).contains(n)).ok_or(BAD)?;
            }
            check(rect[0] < rect[2] && rect[1] < rect[3], BAD)?;
            let mut closed = [true, true, false, false];
            if let Some(flags) = r.get("closed") {
                for (dst, x) in closed.iter_mut().zip(list(flags, 4, 4)?) {
                    *dst = boolean(x)?;
                }
            }
            group.push(Zone { rect, closed, part });
        }
        result.push(group);
    }
    Ok(result)
}

/// Whether this event can expose its own zones to a part press. Keep in
/// sync with Pet::tappable, Pet::display and Session::probe. An actual
/// walk or landing is grounded; a borrowed landing picture has no binding.
fn part_entry(event: Event) -> bool {
    use Event::*;
    match event {
        Hold | Fall | Rise | Glide | Peek | Climb | Hang | RoamFlyUp | RoamFlyDown | RoamHopUp
        | RoamHopDown => false,
        // High fives and motion cues clear the displayed zone set.
        Offer | Hit | DragCatch | DragUnhook | DragLift | DragWait | PlaceSide | PlaceTop
        | ThrowUp | ThrowLevel | ThrowDown | AirApex | AirCeiling | AirWallUp | AirWallDown
        | HangDrop | LedgeLost | LedgeBlocked | LedgeAdjust | TravelTurn | RideLeft | RideRight
        | RideUp | RideDown | RideStop | DragSwing | EchoFirst | EchoSecond | EchoThird => false,
        // ChatOpen only runs during chat. Parts and menu items need their
        // own parameters and are traversed separately below.
        ChatOpen | Part | Manual | LedgeHide | LedgeReveal | LedgeBalance | LedgeFish
        | LedgeNap | CornerNest | CrossPoint | CrossReady | CrossAir | CrossLand | ChainPair
        | ChainRepeat | BubbleLift | BubblePop => false,
        RoamFlyReady | RoamHopReady | Front | Rest | Stand | Walk | Run | Land | LandEntry
        | LandPlaceLedge | LandCatchLedge | LandClimb | LandHard | LandGlide | LandSoft
        | LandThrow | Pat | Hover | InviteTimeout | ReunionCalm | ReunionPlay | IdleLook
        | IdlePlay | IdleRest | IdleHop | IdleTidy | IdleStretch | IdleRoll | IdleWave
        | IdleSurprise | ChatGreet | ChatAffection | ChatJoke | AnswerCozy | AnswerTidy
        | AnswerBreeze | AnswerSpark | AnswerLook | AnswerTap | AnswerGaze | AnswerRest
        | AnswerSurprise | AnswerHop | AnswerRoll | AnswerStretch => true,
    }
}

fn reachable_parts(
    compiled: &bindings::Compiled,
    clips: &[Clip],
    zones: &[Vec<Zone>],
    check_overlap: bool,
) -> Vec<bool> {
    // Only the winners of direct/default resolution can be displayed.
    let mut pending: Vec<Key> = Event::ALL
        .into_iter()
        .filter(|&event| part_entry(event))
        .filter_map(|event| compiled.events[event as usize].map(|b| b.clip))
        .collect();
    // An array's non-primary variants can expose their own part zones.
    pending.extend(compiled.activities.iter().map(|item| item.clip));
    for item in &compiled.menu {
        if let MenuTarget::Clip(key) = item.target {
            pending.push(key);
        }
    }
    // A part reaction can expose further parts on a subsequent press.
    // Visit each group and follow each binding once, never seeding a
    // disconnected cycle from its own reaction. Overlap is a hit-test rule.
    let mut visited = vec![false; zones.len()];
    let mut seen = vec![false; compiled.parts.len()];
    while let Some(key) = pending.pop() {
        let set = clips[key].zones as usize;
        if set == 0 || visited[set - 1] {
            continue;
        }
        visited[set - 1] = true;
        let group = &zones[set - 1];
        let winners = if check_overlap {
            chains::winners(group)
        } else {
            u64::MAX
        };
        for (i, zone) in group.iter().enumerate() {
            if winners & (1 << i) != 0 && !seen[zone.part] {
                seen[zone.part] = true;
                if let Some(binding) = compiled.parts[zone.part] {
                    pending.push(binding.clip);
                }
            }
        }
    }
    seen
}

fn part_capability(
    compiled: &bindings::Compiled,
    clips: &[Clip],
    zones: &[Vec<Zone>],
) -> Result<Capability> {
    if compiled.parts.iter().all(Option::is_none) {
        return Ok(Capability::None);
    }
    let seen = reachable_parts(compiled, clips, zones, false);
    let mut kind = Capability::None;
    for (binding, seen) in compiled.parts.iter().zip(seen) {
        if let Some(binding) = binding {
            check(seen, Error(-5, "unreachable touch part"))?;
            if kind != Capability::Direct {
                kind = binding.kind;
            }
        }
    }
    Ok(kind)
}

impl Pack {
    pub fn parse(bytes: &[u8]) -> Result<Self> {
        let v = json::parse(bytes)?;
        let schema = match v.get("schema").and_then(Value::as_u64) {
            Some(n @ (6 | 7)) => n as u32,
            _ => return Err(Error(-3, "unsupported schema")),
        };
        let m = obj(
            &v,
            &[
                "schema",
                "packId",
                "version",
                "displayName",
                "defaultName",
                "cell",
                "columns",
                "rows",
                "baseline",
                "facing",
                "hit",
                "cellMap",
                "sha256",
                "actions",
                "events",
                "zones",
                "transitions",
                "manual",
                "reactions",
                "defaults",
                "chains",
            ],
        )?;
        let (mut info, cells) = layout(m, schema)?;
        let strings = names(m)?;
        let stamp = PackStamp::new(&strings[0], &strings[1], Sha256::digest(bytes).into())
            .ok_or(Error(-6, "invalid packId or version"))?;
        let left = match choice(m, "facing", "right")? {
            "left" => true,
            "right" => false,
            _ => return Err(BAD),
        };
        check(choice(m, "hit", "alpha")? == "alpha", BAD)?;
        let (path, poses) = motion::path(m.get("transitions"), info.logical_count)?;
        let empty = Object::new();
        let groups = table(m, "zones", 256)?.unwrap_or(&empty);
        let mut names = motion::Names::new();
        for (i, k) in groups.keys().enumerate() {
            names.insert(identifier(k)?, i + 1);
        }
        let clips = motion::clips(
            list(required(m, "actions")?, 1, 1024)?,
            info.logical_count,
            &poses,
            &names,
        )?;
        let mut parts = motion::Names::new();
        let zones = geometry(groups, &mut parts)?;
        let compiled = bindings::compile(m, &clips, &parts)?;
        for event in Event::ALL.into_iter().filter(|e| e.dedicated()) {
            if let Some(binding) = compiled.events[event as usize] {
                check(!event.bubble() || schema == 7, BAD)?;
                let frames = &clips[binding.clip].frames;
                check(
                    cells[frames[0] as usize] != cells[frames[1] as usize]
                        && m["actions"][binding.clip].get("pose").is_none(),
                    Error(-6, "requires distinct cells and no transition pose"),
                )?;
            }
        }
        let part_capability = part_capability(&compiled, &clips, &zones)?;
        let chains = chains::compile(m.get("chains"), schema, &parts, &compiled, &clips, &zones)?;
        let bindings::Compiled {
            events,
            parts,
            menu,
            activities,
            offer,
        } = compiled;
        info.menu_count = menu.len() as u32;
        info.clip_count = clips.len() as u32;
        info.zone_count = zones.len() as u32;
        let mut used = vec![false; info.physical_count as usize];
        for &tile in path.tiles.iter().chain(
            clips
                .iter()
                .flat_map(|c| c.frames.iter().chain(std::iter::once(&c.reduced))),
        ) {
            used[cells[tile as usize] as usize] = true;
        }
        Ok(Pack {
            info,
            strings,
            left,
            cells,
            used,
            clips,
            events,
            path,
            menu,
            activities,
            stamp,
            parts,
            part_capability,
            chains,
            offer,
            zones,
        })
    }
}
