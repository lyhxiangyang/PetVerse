pub(super) mod proactive;
use super::{json::*, *};
use Event::*;
use serde_json::Value;
use std::collections::{BTreeMap, BTreeSet};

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

fn layout(m: &Object) -> Result<(PvPackInfo, Vec<u32>)> {
    check(
        m.get("schema").and_then(Value::as_u64) == Some(3),
        Error(-3, "unsupported schema"),
    )?;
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
        schema: 3,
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

fn strings(m: &Object) -> Result<[String; 9]> {
    let id = identifier(string(required(m, "id")?)?)?.to_owned();
    let version = string(required(m, "version")?)?;
    check(
        version.split('.').count() == 3
            && version
                .split('.')
                .all(|s| (1..=6).contains(&s.len()) && s.bytes().all(|b| b.is_ascii_digit())),
        Error(-6, "invalid version"),
    )?;
    let name = |key| {
        let s = text(string(required(m, key)?)?, 96)?;
        check(s.chars().count() <= 24, LIMIT)?;
        Ok(s)
    };
    Ok([
        id,
        version.to_owned(),
        name("displayName")?,
        name("defaultName")?,
        text(choice(m, "welcome", "你好呀！")?, 511)?,
        text(choice(m, "help", "单击摸摸，双击互动，按住拖动。")?, 2047)?,
        text(choice(m, "patLabel", "摸摸头")?, 511)?,
        text(choice(m, "acceptLabel", "回应击掌")?, 511)?,
        text(choice(m, "offerHint", "举爪等你击掌")?, 511)?,
    ])
}

fn bubble(m: &Object, key: &str, default: Bubble) -> Result<Bubble> {
    let Some(value) = m.get(key) else {
        return Ok(default);
    };
    match string(value)? {
        "cloud" => Ok(Bubble::Cloud),
        "ears" => Ok(Bubble::Ears),
        "night" => Ok(Bubble::Night),
        "note" => Ok(Bubble::Note),
        "burst" => Ok(Bubble::Burst),
        "mist" => Ok(Bubble::Mist),
        _ => Err(Error(-6, "invalid bubble style")),
    }
}

struct Bindings<'a> {
    clips: &'a [Clip],
    ids: BTreeMap<&'a str, Key>,
    custom: BTreeMap<&'a str, Key>,
    events: [Option<Key>; Event::COUNT],
}

impl<'a> Bindings<'a> {
    fn new(m: &'a Object, clips: &'a [Clip]) -> Result<Self> {
        let mut ids = BTreeMap::new();
        for (i, c) in clips.iter().enumerate() {
            check(
                ids.insert(c.id.as_str(), i).is_none(),
                Error(-6, "duplicate action id"),
            )?;
        }
        let mut events = [None; Event::COUNT];
        let mut custom = BTreeMap::new();
        for (name, v) in table(m, "events", 1024 + Event::COUNT)?.ok_or(REFERENCE)? {
            let key = *ids.get(string(v)?).ok_or(REFERENCE)?;
            if let Some(ev) = Event::parse(name) {
                if matches!(ev, Pat | Face | Belly | Wing | Paw | Offer | Hit) {
                    check(
                        !clips[key].looping,
                        Error(-6, "looping touch or invitation"),
                    )?;
                }
                events[ev as usize] = Some(key);
            } else {
                let slug = name
                    .strip_prefix("custom.")
                    .ok_or(Error(-5, "unknown event"))?;
                check(
                    (1..=48).contains(&slug.len())
                        && slug.as_bytes()[0].is_ascii_lowercase()
                        && slug.bytes().all(|b| {
                            b.is_ascii_lowercase() || b.is_ascii_digit() || b"-_".contains(&b)
                        })
                        && !clips[key].looping,
                    Error(-6, "invalid custom event"),
                )?;
                custom.insert(name.as_str(), key);
            }
        }
        check(custom.len() <= 1024, LIMIT)?;
        check(
            events[Front as usize].is_some(),
            Error(-5, "missing pose.sit"),
        )?;
        let offer = events[Offer as usize];
        let hit = events[Hit as usize];
        check(
            offer.is_some() == hit.is_some(),
            Error(-5, "incomplete invitation"),
        )?;
        let mut codes = BTreeMap::new();
        for (i, c) in clips.iter().enumerate() {
            if let Some(old) = codes.insert(c.code, i) {
                check(
                    c.code == 21
                        && offer != hit
                        && [offer, hit].contains(&Some(i))
                        && [offer, hit].contains(&Some(old)),
                    Error(-6, "duplicate legacyAction"),
                )?;
            }
            if c.gait.is_some() {
                check(
                    events[Walk as usize] == Some(i) || events[Run as usize] == Some(i),
                    Error(-6, "gait requires travel binding"),
                )?;
            }
        }
        Ok(Self {
            clips,
            ids,
            events,
            custom,
        })
    }

    fn show(&self, m: &Object) -> Result<Key> {
        let key = match (m.get("clip"), m.get("event")) {
            (Some(v), None) => self.ids.get(string(v)?),
            (None, Some(v)) => self.custom.get(string(v)?),
            _ => return Err(Error(-6, "expected one clip or custom event")),
        }
        .copied()
        .ok_or(REFERENCE)?;
        check(!self.clips[key].looping, Error(-6, "show must finish"))?;
        Ok(key)
    }

    fn menu(&self, m: &Object) -> Result<Vec<MenuItem>> {
        let mut labels = BTreeSet::new();
        let mut codes = BTreeSet::new();
        let mut menu = Vec::new();
        for item in optional(m, "manual", 128)? {
            let item = obj(item, &["label", "clip", "event", "invite", "legacyEvent"])?;
            let label = text(string(required(item, "label")?)?, 128)?;
            check(
                label.chars().count() <= 32 && labels.insert(label.clone()),
                BAD,
            )?;
            let legacy = item
                .get("legacyEvent")
                .map(|v| number(v, 21, 26))
                .transpose()?;
            if let Some(code) = legacy {
                check(codes.insert(code), BAD)?;
            }
            let target = if let Some(v) = item.get("invite") {
                check(
                    boolean(v)?
                        && !item.contains_key("clip")
                        && !item.contains_key("event")
                        && self.events[Offer as usize].is_some()
                        && legacy.is_none_or(|c| c == 21),
                    BAD,
                )?;
                MenuTarget::Invite
            } else {
                check(legacy != Some(21), BAD)?;
                MenuTarget::Clip(self.show(item)?)
            };
            menu.push(MenuItem {
                label,
                target,
                legacy,
            });
        }
        Ok(menu)
    }

    fn activities(&self, m: &Object) -> Result<Vec<Activity>> {
        let mut seen = BTreeSet::new();
        let mut items = Vec::new();
        for item in optional(m, "autonomy", 1024)? {
            let a = obj(
                item,
                &[
                    "clip",
                    "event",
                    "base",
                    "moodDiv",
                    "energyDiv",
                    "fatigueDiv",
                    "energyDelta",
                    "category",
                    "returnPose",
                ],
            )?;
            let clip = self.show(a)?;
            check(seen.insert(clip), BAD)?;
            let base = number(required(a, "base")?, 1, 10000)?;
            let divisor = |k: &str| a.get(k).map_or(Ok(0), |v| number(v, 1, 100));
            let divisors = [
                divisor("moodDiv")?,
                divisor("energyDiv")?,
                divisor("fatigueDiv")?,
            ];
            let delta = a.get("energyDelta").map_or(Ok(0), |v| {
                v.as_i64().filter(|d| (-100..=100).contains(d)).ok_or(BAD)
            })? as i32;
            let category = match a.get("category").map(string).transpose()? {
                Some("play") => Category::Play,
                Some("rest") => Category::Rest,
                Some("idle") => Category::Idle,
                Some(_) => return Err(BAD),
                None if delta < 0 => Category::Play,
                None if delta > 0 => Category::Rest,
                None => Category::Idle,
            };
            let previous = match choice(a, "returnPose", "sit")? {
                "sit" => false,
                "previous" => true,
                _ => return Err(BAD),
            };
            items.push(Activity {
                clip,
                category,
                base,
                divisors,
                delta,
                previous,
            });
        }
        Ok(items)
    }

    fn reunion(&self, m: &Object) -> Result<Option<[Key; 2]>> {
        let eligible = |&k: &Key| {
            !self.clips[k].looping
                && self.clips[k].duration <= 2000
                && self.events[Offer as usize] != Some(k)
                && self.events[Hit as usize] != Some(k)
        };
        let Some(value) = m.get("reunion") else {
            // In older packs a greeting may be looping, long, or absent.
            return Ok(self.events[Hover as usize].filter(eligible).map(|k| [k; 2]));
        };
        let clips = obj(value, &["calm", "play"])?;
        let resolve = |field| -> Result<Key> {
            let id = string(required(clips, field)?)?;
            let k = *self.ids.get(id).ok_or(REFERENCE)?;
            check(eligible(&k), BAD)?;
            Ok(k)
        };
        Ok(Some([resolve("calm")?, resolve("play")?]))
    }

    fn replies(&self, m: &Object) -> Result<[Vec<Reply>; 3]> {
        let mut replies: [Vec<Reply>; 3] = Default::default();
        let input = m
            .get("replies")
            .map(|v| obj(v, &["greet", "affection", "joke"]))
            .transpose()?;
        for (i, (name, fallback, default)) in [
            ("greet", "你好呀！", Bubble::Cloud),
            ("affection", "陪你坐一会儿。", Bubble::Ears),
            ("joke", "今天也要开心呀！", Bubble::Burst),
        ]
        .into_iter()
        .enumerate()
        {
            let Some(lines) = input.and_then(|o| o.get(name)) else {
                replies[i].push(Reply {
                    text: fallback.into(),
                    motion: ReplyMotion::Sit,
                    bubble: default,
                });
                continue;
            };
            for line in list(lines, 1, 64)? {
                let line = obj(line, &["text", "gesture", "clip", "event", "bubble"])?;
                let text = text(string(required(line, "text")?)?, 511)?;
                let slots = text.matches("{name}").count();
                check(slots <= 1 && text.len() + 90 * slots <= 511, LIMIT)?;
                let motion = if line.contains_key("clip") || line.contains_key("event") {
                    check(!line.contains_key("gesture"), BAD)?;
                    ReplyMotion::Clip(self.show(line)?)
                } else {
                    match choice(line, "gesture", "pose.sit")? {
                        "pose.sit" => ReplyMotion::Sit,
                        "touch.pat" => ReplyMotion::Pat,
                        _ => return Err(BAD),
                    }
                };
                replies[i].push(Reply {
                    text,
                    motion,
                    bubble: bubble(line, "bubble", default)?,
                });
            }
        }
        Ok(replies)
    }

    fn zones(&self, groups: &Object) -> Result<Vec<Vec<Zone>>> {
        let mut total = 0;
        let mut result = Vec::new();
        for rows in groups.values() {
            let mut group = Vec::new();
            for row in list(rows, 1, 64)? {
                total += 1;
                check(total <= 2048, LIMIT)?;
                let r = obj(row, &["event", "rect", "closed"])?;
                let event = string(required(r, "event")?)?;
                let touch = match Event::parse(event) {
                    Some(Pat) => Touch::Pat,
                    Some(e @ (Face | Belly | Wing | Paw)) => Touch::Region(self.events[e as usize]),
                    _ => Touch::Region(Some(*self.custom.get(event).ok_or(REFERENCE)?)),
                };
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
                group.push(Zone {
                    rect,
                    closed,
                    touch,
                });
            }
            result.push(group);
        }
        Ok(result)
    }
}

impl Pack {
    pub fn parse(bytes: &[u8]) -> Result<Self> {
        let v = json::parse(bytes)?;
        let m = obj(
            &v,
            &[
                "schema",
                "id",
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
                "autonomy",
                "reunion",
                "proactive",
                "replies",
                "welcome",
                "welcomeBubble",
                "help",
                "patLabel",
                "acceptLabel",
                "offerHint",
            ],
        )?;
        let (mut info, cells) = layout(m)?;
        let strings = strings(m)?;
        let welcome_bubble = bubble(m, "welcomeBubble", Bubble::Cloud)?;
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
        let b = Bindings::new(m, &clips)?;
        let menu = b.menu(m)?;
        let activities = b.activities(m)?;
        let reunion = b.reunion(m)?;
        let replies = b.replies(m)?;
        let proactive = b.proactive(m)?;
        let zones = b.zones(groups)?;
        let events = b.events;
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
            reunion,
            welcome_bubble,
            replies,
            proactive,
            zones,
        })
    }
}
