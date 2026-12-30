use super::*;
use crate::pet::ledge::pv_ledge_pair;
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;

// Freeze wire meanings here, outside the framework's event catalogue.
const GROUPS: &[(u32, &str)] = &[
    (
        1000,
        "pose.base pose.rest pose.stand travel.walk travel.run drag.hold air.fall air.rise air.glide land \
    edge.peek edge.climb edge.hang touch.pat touch.part hover.greet invite.offer invite.hit manual reunion.calm reunion.play",
    ),
    (
        1101,
        "drag.catch drag.unhook drag.lift drag.wait place.side place.top throw.up throw.level throw.down \
    air.apex air.ceiling air.wall_up air.wall_down edge.hang_drop land.entry land.place_ledge land.catch_ledge \
    land.climb land.hard land.glide land.soft land.throw ledge.lost ledge.blocked ledge.adjust travel.turn chat.open invite.timeout",
    ),
    (
        1201,
        "idle.look idle.play idle.rest idle.hop idle.tidy idle.stretch idle.roll idle.wave idle.surprise",
    ),
    (1301, "chat.greet chat.affection chat.joke"),
    (
        1401,
        "answer.cozy answer.tidy answer.breeze answer.spark answer.look answer.tap answer.gaze answer.rest \
    answer.surprise answer.hop answer.roll answer.stretch",
    ),
    (
        1501,
        "ride.left ride.right ride.up ride.down ride.stop drag.swing",
    ),
    (1511, "echo.first echo.second echo.third"),
    (
        1601,
        "roam.fly.ready roam.fly.up roam.fly.down roam.hop.ready roam.hop.up roam.hop.down",
    ),
    (
        1701,
        "ledge.hide ledge.reveal ledge.balance ledge.fish ledge.nap corner.nest",
    ),
    (1711, "cross.point cross.ready cross.air cross.land"),
    (1801, "chain.pair chain.repeat"),
    (1901, "bubble.lift bubble.pop"),
];

pub(super) struct Book {
    pub name: &'static str,
    pub source: Value,
    pub digest: String,
    pub pack: TestPack,
    pub names: BTreeMap<u32, &'static str>,
    cells: u32,
    raster: Option<raster::Atlas>,
}

pub(super) fn hash(bytes: &[u8]) -> String {
    format!("{:x}", Sha256::digest(bytes))
}

impl Book {
    pub fn new(name: &'static str, bytes: &[u8]) -> Self {
        let source: Value = serde_json::from_slice(bytes).unwrap();
        let path = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("../../assets")
            .join(name);
        assert!(fs::read(path.join("manifest.json")).unwrap() == bytes);
        for image in ["atlas.png", "portrait.png"] {
            assert_eq!(
                hash(&fs::read(path.join(image)).unwrap()),
                source["sha256"][image]
            );
        }
        // Reproduced by "node tools/event-coverage.mjs atlas". Within
        // each pinned file every cell in 0..cells has visible pixels
        // and is distinct even after horizontal reflection and clearing
        // RGB under zero alpha. No PNG dependency in the Rust crate.
        let (atlas, cells) = match name {
            "starmoon" => (
                "6a464092dee1ca6aa58956dc2b42838c0352c0517c16931154179e956953e906",
                256,
            ),
            "qingya" => (
                "c9a6aa92817a5e529512a1932743e553225f2872f44265ae5db66edf837a2837",
                220,
            ),
            _ => unreachable!(),
        };
        assert_eq!(source["sha256"]["atlas.png"], atlas);
        assert_eq!(source["schema"], 7);
        if name == "qingya" {
            assert_eq!(source["version"], "1.6.0");
            assert_eq!(source["events"]["idle.play"], json!(["raindrop", "canopy"]));
            assert_eq!(source["events"]["idle.wave"], json!(["wave", "post"]));
        }
        assert!(matches!(source["facing"].as_str(), Some("left" | "right")));
        assert_eq!(source["defaults"], json!({}));
        let pack = TestPack::new(bytes);
        assert_eq!(unsafe { api::pv_pack_is_bundled(pack.0) }, 1);
        let mut names = BTreeMap::new();
        for &(first, group) in GROUPS {
            for (i, key) in group.split_whitespace().enumerate() {
                let code = first + i as u32;
                assert!(names.insert(code, key).is_none());
                let mut direct = 0;
                assert_eq!(
                    unsafe { api::pv_pack_capability(pack.0, code, &mut direct) },
                    0
                );
                assert_eq!(direct, 1, "{name} {key} must have a direct binding");
            }
        }
        assert_eq!(names.keys().filter(|&&code| code < 1900).count(), 100);
        assert_eq!(names.len(), 102);
        assert_eq!(source["events"].as_object().unwrap().len(), 104);
        Self {
            name,
            raster: raster::Atlas::for_export(&path, &source),
            source,
            digest: hash(bytes),
            pack,
            names,
            cells,
        }
    }

    pub fn draw(&self, frame: &PvFrameEx, hit: Option<[f64; 2]>) -> Option<String> {
        self.raster.as_ref().map(|atlas| atlas.draw(frame, hit))
    }

    // PvFrame.facing_left is the final image flip, not the travel direction.
    pub fn faces_left(&self, flip: u32) -> bool {
        assert!(flip <= 1);
        (flip == 1) != (self.source["facing"] == "left")
    }

    pub fn text(&self, field: u32, index: u32) -> String {
        let mut buf = [0; 512];
        let n =
            unsafe { api::pv_pack_text(self.pack.0, field, index, buf.as_mut_ptr().cast(), 512) };
        assert!(n > 0 && n < 512);
        assert_eq!(buf[n as usize], 0);
        String::from_utf8(buf[..n as usize].to_vec()).unwrap()
    }

    pub fn expected(&self, code: u32, param: &Value) -> &Value {
        let m = &self.source;
        if code == 1018 {
            return &m["manual"][param["menu"].as_u64().unwrap() as usize - 1]["clip"];
        }
        let key = self.names[&code];
        let binding = if code == 1014 {
            &m["events"][format!("{key}.{}", param["part"].as_str().unwrap())]
        } else {
            &m["events"][key]
        };
        // Seed 19 must still witness the original raindrop and wave.
        // The extra two turns have their own independent idle suite.
        if self.name == "qingya" && matches!(code, 1202 | 1208) {
            &binding[0]
        } else if let Some(r) = binding["reaction"].as_str() {
            &m["reactions"][r]["clip"]
        } else {
            binding
        }
    }
}

impl Host<'_> {
    // Restrict a witness to the first uninterrupted, non-transition run
    // after the specified input. A second performance cannot complete it.
    #[track_caller]
    pub fn claim(&mut self, from: usize, code: u32, param: Value) {
        self.claim_mode(from, code, param, 0);
    }

    // Reduced captures are always attached to an independent normal run.
    // They never enter the event, direction or visible-change totals.
    #[track_caller]
    pub fn claim_mode(&mut self, from: usize, code: u32, param: Value, mode: u32) {
        assert!(matches!(mode, 0 | 5 | 9));
        let ledge = (1701..=1714).contains(&code);
        let samples = &self.samples[from..];
        let valid =
            |s: &host::Sample| s.frame.event == code && s.frame.flags & flags::TRANSITION == 0;
        let Some(first) = samples.iter().position(valid) else {
            let mut events: Vec<_> = samples.iter().map(|s| s.frame.event).collect();
            events.dedup();
            events.truncate(32);
            panic!(
                "{} {} {} missing {code} {param}, observed {events:?}",
                self.book.name, self.size, self.scene
            );
        };
        let run = &samples[first..];
        let f = run[0].frame;
        let name = self.book.names[&code];
        let expected = self.book.expected(code, &param);
        let clip = self.book.text(8, f.clip);
        assert!(
            expected == &clip
                || expected
                    .as_array()
                    .is_some_and(|v| v.contains(&json!(clip))),
            "{name} expected {expected} saw {clip} {param}"
        );
        let m = &self.book.source;
        let action = &m["actions"][f.clip as usize];
        assert_eq!(action["id"], clip);
        if (1201..=1209).contains(&code) {
            assert_eq!(self.scene, "idle");
            assert_eq!(action["frames"][0], f.base.tile);
            let before = samples[..first]
                .iter()
                .rev()
                .find(|s| s.frame.event != code)
                .unwrap();
            let after = run.iter().find(|s| s.frame.event != code).unwrap();
            assert!(matches!(before.frame.event, 1000 | 1001));
            assert_eq!(
                after.frame.event,
                if matches!(code, 1201 | 1203) {
                    before.frame.event
                } else {
                    1000
                }
            );
        }
        if matches!(code, 1019 | 1020 | 1401..=1412 | 1801 | 1802 | 1901 | 1902)
            || self.scene.starts_with("chain.")
        {
            assert_eq!(first, 0, "late first sample for {name}");
            let opening = if mode == 9 {
                &action["reduced"]
            } else {
                &action["frames"][0]
            };
            assert_eq!(opening, f.base.tile);
        }
        let mut pair = [0; 2];
        if ledge {
            assert_eq!(expected, &clip);
            assert_eq!(self.book.faces_left(f.base.facing_left), param["left"]);
            assert_eq!(
                unsafe { pv_ledge_pair(self.book.pack.0, code, pair.as_mut_ptr()) },
                0
            );
            assert_ne!(pair[0], pair[1]);
            assert_eq!(pair[0], f.physical);
            assert_eq!(action["frames"][0], f.base.tile);
        }
        let mut frames = Vec::new();
        let mut different = 0;
        let mut until = run[0].at;
        for s in run
            .iter()
            .take_while(|s| valid(s) && s.frame.input_stamp == f.input_stamp)
        {
            let b = s.frame.base;
            assert_eq!(s.at, until);
            assert_eq!(s.frame.clip, f.clip);
            assert_eq!(
                (b.size, b.action, b.reduced, b.paused, b.adopted),
                (
                    self.size,
                    f.clip + 1,
                    u32::from(mode == 9),
                    u32::from(mode == 5),
                    1
                )
            );
            assert_eq!(s.frame.reserved, 0);
            assert_ne!(s.frame.input_stamp, 0);
            if mode == 9 {
                assert_eq!(action["reduced"], b.tile);
            }
            assert!(
                action["frames"]
                    .as_array()
                    .unwrap()
                    .contains(&json!(b.tile)),
                "{name} tile {}",
                b.tile
            );
            let cell = m["cellMap"][b.tile as usize]
                .as_u64()
                .unwrap_or(b.tile.into());
            assert_eq!(cell, u64::from(s.frame.physical));
            assert!(s.frame.physical < self.book.cells);
            assert_eq!(b.facing_left, f.base.facing_left, "{name}");
            if ledge {
                assert_eq!(s.frame.zone_set, 0);
                assert_eq!(
                    s.support,
                    match code {
                        1706 | 1713 => 0,
                        1714 => 2,
                        _ => 1,
                    }
                );
                let air = flags::CROSS_AIR | flags::AIRBORNE;
                assert_eq!(
                    s.frame.flags & (air | flags::ROAM_AIR),
                    if code == 1713 { air } else { 0 }
                );
            }
            if matches!(code, 1801 | 1802 | 1901 | 1902) {
                assert_eq!((s.frame.zone_set, s.support), (0, 0));
                assert_eq!(self.book.faces_left(b.facing_left), param["left"]);
            }
            assert_ne!(b.next_ms, 0);
            assert!(s.dt <= if self.display { 17 } else { b.next_ms });
            if different == 0 && s.frame.physical != f.physical {
                different = s.at - run[0].at;
                if ledge {
                    assert_eq!(pair[1], s.frame.physical);
                    assert_eq!(action["frames"][1], b.tile);
                    let first_ms = action["ms"][0].as_u64().unwrap() as u32;
                    let slack = if self.display { 17 } else { 0 };
                    assert!(first_ms.abs_diff(different) <= slack, "{name} first cell");
                }
            }
            assert!(s.dt > 0);
            until += s.dt;
            frames.push(
                json!({"at":s.at,"ms":s.dt,"tile":b.tile,"physical":cell,"left":b.facing_left,
                "flags":s.frame.flags,"zones":s.frame.zone_set,"next_ms":b.next_ms,
                "x":b.x,"y":b.y,"support":host::alias(s.support),
                "event":s.frame.event,"clip":s.frame.clip,"action":b.action,"reserved":s.frame.reserved,
                "paused":b.paused,"reduced":b.reduced,"rgba":self.book.draw(&s.frame,None)}),
            );
        }
        assert!(
            (different > 0) == (mode != 9),
            "{} {} {name} {param} wrong motion in mode {mode} over {} ms",
            self.book.name,
            self.size,
            until - run[0].at
        );
        if !self.display && mode == 0 {
            let first_ms = match code {
                1107 => Some(32),
                1007 => Some(56),
                1108 | 1109 | 1114 | 1123 | 1124 | 1126 | 1603 | 1606 => Some(40),
                _ => None,
            };
            if let Some(ms) = first_ms {
                assert_eq!(different, ms, "{name} first cell");
            }
            let ms = match code {
                1107 => Some(64),
                1108 | 1109 | 1114 | 1123 | 1124 | 1126 => Some(80),
                1601 | 1604 => Some(620),
                _ => None,
            };
            if let Some(ms) = ms {
                assert_eq!(until - run[0].at, ms, "{name}");
            }
        }
        let life = run[0]
            .life
            .as_ref()
            .expect("capture starts at an observed boundary");
        // A first-ever adoption intentionally has no caller-selected
        // personality. Its random mind is irrelevant to the entry drop.
        let mut row = json!({"event":code,"name":name,"param":param,"clip":clip,"index":f.clip,
            "life":{"days":life.days,"energy":life.energy,"mood":life.mood,"mind":(code!=1115).then_some(life.mind),
            "flags":life.flags,"quiet_ms":life.quiet_left_ms,"reward_ms":life.reward_left_ms},
            "start":run[0].at,"end":until,"different_ms":different,"frames":frames});
        if ledge {
            row["pair"] = json!(pair);
            row["life"]["activity"] = json!(life.activity);
            row["life"]["curiosity"] = json!(life.curiosity);
        }
        self.rows.push(row);
    }
}
