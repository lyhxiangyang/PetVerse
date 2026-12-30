//! Serial public-ABI regressions. Each host has an isolated in-memory profile,
//! a fixed synthetic work area and a clock advanced only by Replay::step.
use super::{GRID_A, TestPack, epoch, motion::Replay};
use crate::{
    PvFrameEx,
    action::{Capability, Event, Event::*},
    flags::*,
    pack::{BUNDLED, Pack, QINGYA},
    pet::echo::*,
    windows::PvWindow,
};
use serde_json::{Value, json};

mod bubble;
mod drum;
mod held;
mod ride;

const LEDGE: PvWindow = PvWindow {
    id: 7,
    left: 100.,
    top: 360.,
    right: 800.,
    bottom: 590.,
};
const PLAY: [&str; 9] = [
    "ride.left",
    "ride.right",
    "ride.up",
    "ride.down",
    "ride.stop",
    "drag.swing",
    "echo.first",
    "echo.second",
    "echo.third",
];

fn setup(data: &[u8], size: u32) -> Replay {
    let host = Replay::with_pack(&TestPack::new(data));
    host.command(13);
    host.command(if size == 96 { 7 } else { 8 });
    assert_eq!(host.step(0).base.size, size as f64);
    host
}

fn each(mut check: impl FnMut(&Replay, &Pack, u32)) {
    for data in [BUNDLED, QINGYA] {
        let pack = Pack::parse(data).unwrap();
        for size in [96, 104] {
            check(&setup(data, size), &pack, size);
        }
    }
}

fn place(h: &Replay, size: u32) {
    h.windows(&[LEDGE]);
    h.release(400., LEDGE.top - f64::from(size) * 250. / 256., 0., 0.);
    assert_eq!(h.support(), LEDGE.id);
    assert_eq!(h.step(0).event, LandPlaceLedge.code());
    assert_eq!(h.step(350).event, Front.code());
    assert_eq!(h.life().quiet_left_ms, 300_000);
    h.windows(&[LEDGE]);
}

fn translate(h: &Replay, w: &mut PvWindow, elapsed: u32, dx: f64, dy: f64) -> PvFrameEx {
    h.step(elapsed);
    w.left += dx;
    w.right += dx;
    w.top += dy;
    w.bottom += dy;
    h.windows(&[*w]);
    h.step(0)
}

fn reset(h: &Replay) {
    assert_eq!(pv_play_reset(h.0, epoch(h.0)), 0);
}

fn manifest() -> Value {
    serde_json::from_slice(BUNDLED).unwrap()
}

fn omit(v: &mut Value, key: &str) -> Value {
    v["events"].as_object_mut().unwrap().remove(key).unwrap()
}

fn preview(v: &Value) -> Replay {
    let h = Replay::preview(v);
    h.command(13);
    h
}

fn parse(v: &Value) -> Result<Pack, i32> {
    Pack::parse(&serde_json::to_vec(v).unwrap()).map_err(|e| e.0)
}

#[test]
fn both_actors_bind_the_frozen_sequence_and_one_shot_durations() {
    for (data, first, total) in [(BUNDLED, 33, 86), (QINGYA, 36, 97)] {
        let pack = Pack::parse(data).unwrap();
        assert_eq!(pack.info.clip_count, total);
        for (i, name) in ["land.place_ledge", "land.catch_ledge"]
            .into_iter()
            .chain(PLAY)
            .enumerate()
        {
            let event = Event::parse(name).unwrap();
            assert_eq!(pack.capability(event), Capability::Direct);
            let clip = &pack.clips[pack.key(event)];
            assert!(!clip.looping);
            assert_eq!(clip.code, first + i as u32);
            match event {
                DragSwing => assert_eq!(clip.duration, 460),
                EchoFirst | EchoSecond | EchoThird => {
                    assert_eq!(clip.duration, 160);
                    assert_eq!(clip.frames[1], if data == BUNDLED { 225 } else { 134 });
                    assert_eq!((clip.beat(0), clip.beat(85)), ((0, 85), (1, 75)));
                }
                LandPlaceLedge | LandCatchLedge => assert_eq!(clip.duration, 183),
                _ => assert!(clip.duration <= 600),
            }
        }
        assert_eq!(
            pack.clips[pack.key(RideLeft)].frames,
            pack.clips[pack.key(RideRight)].frames
        );
        for event in [DragCatch, DragWait] {
            assert_eq!(pack.capability(event), Capability::Direct);
        }
    }
}

#[test]
fn optional_plays_validate_direct_and_hidden_defaults_without_borrowing_authority() {
    let mut source = manifest();
    let mut alternatives = manifest();
    for key in PLAY {
        let clip = omit(&mut alternatives, key);
        alternatives["defaults"][key] = clip;
        omit(&mut source, key);
    }
    let absent = parse(&source).unwrap();
    let fallback = parse(&alternatives).unwrap();
    for key in PLAY {
        let event = Event::parse(key).unwrap();
        assert_eq!(absent.capability(event), Capability::None);
        assert_eq!(fallback.capability(event), Capability::Default);
        assert_eq!(absent.key(event), absent.base());
        for hidden in [false, true] {
            let mut v = manifest();
            let field = if hidden { "defaults" } else { "events" };
            v[field][key] = json!("test.play");
            let (ms, bad) = match event {
                DragSwing => (1200, 1201),
                EchoFirst | EchoSecond | EchoThird => (180, 181),
                _ => (600, 601),
            };
            v["actions"]
                .as_array_mut()
                .unwrap()
                .push(json!({"id":"test.play","frames":[0],"ms":[ms]}));
            let idx = v["actions"].as_array().unwrap().len() - 1;
            parse(&v).unwrap();
            for (prop, value) in [
                ("ms", json!([bad])),
                ("loop", json!(true)),
                ("stepFrames", json!(2)),
                ("gait", json!({"startOrder":[0]})),
                ("acceptWindow", json!([1, 2])),
            ] {
                let mut invalid = v.clone();
                invalid["actions"][idx][prop] = value;
                assert_eq!(parse(&invalid).err(), Some(-6), "{key} {field} {prop}");
            }
            if event == DragSwing {
                v["actions"][idx]["ms"] = json!([300]);
                parse(&v).unwrap();
                v["actions"][idx]["ms"] = json!([299]);
                assert_eq!(parse(&v).err(), Some(-6));
            }
            v[field][key] = json!("land");
            assert_eq!(parse(&v).err(), Some(-6));
        }
        let mut v = manifest();
        v["reactions"]["test.effect"] = json!({"clip":v["events"][key],"fx":"heart"});
        v["events"][key] = json!({"reaction":"test.effect"});
        assert_eq!(parse(&v).err(), Some(-6));
    }
    for mask in 1..7 {
        let mut v = manifest();
        for (i, key) in PLAY[6..].iter().enumerate() {
            if mask & (1 << i) != 0 {
                omit(&mut v, key);
            }
        }
        assert_eq!(parse(&v).err(), Some(-6));
    }
    let h = preview(&alternatives);
    place(&h, 96);
    let mut window = LEDGE;
    assert_eq!(
        translate(&h, &mut window, 250, 45., 0.).event,
        RideRight.code()
    );
    drum::round(&h, &fallback, 300, 700, false);
    held::swing(&h, 40., 450);
    assert_eq!(h.step(0).event, DragSwing.code());
}

#[test]
fn no_binding_means_no_ride_swing_brake_or_panel() {
    for mut v in [manifest(), serde_json::from_slice(GRID_A).unwrap()] {
        for key in PLAY {
            v["events"].as_object_mut().unwrap().remove(key);
        }
        let h = preview(&v);
        let state = drum::read(&h);
        assert_eq!(state, PvEchoState::default());
        drum::reject(&h, 0, OPEN, -7);
        let p = parse(&v).unwrap();
        let y = LEDGE.top - 96. * f64::from(p.info.baseline) / f64::from(p.info.cell);
        h.windows(&[LEDGE]);
        h.release(400., y, 0., 0.);
        assert_eq!(h.step(350).event, Front.code());
        let mut w = LEDGE;
        assert_eq!(translate(&h, &mut w, 250, 50., 0.).event, Front.code());
        assert_eq!(translate(&h, &mut w, 320, 0., 0.).event, Front.code());
        held::swing(&h, 40., 450);
        assert_eq!(h.step(0).event, Hold.code());
    }
}

#[test]
fn echoes_never_grant_access_to_a_private_zone() {
    for key in &PLAY[6..] {
        let mut v = manifest();
        let clip = v["actions"]
            .as_array_mut()
            .unwrap()
            .iter_mut()
            .find(|a| a["id"] == *key)
            .unwrap();
        clip["zones"] = json!("private");
        v["zones"]["private"] = json!([{"part":"orphan","rect":[0.1,0.1,0.4,0.4]}]);
        v["events"]["touch.part.orphan"] = json!("echo.first");
        assert_eq!(parse(&v).err(), Some(-5));
    }
}
