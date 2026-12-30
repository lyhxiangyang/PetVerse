mod behavior;
mod bubbles;
mod chain;
mod climb;
mod content;
mod gestures;
mod manifest;
mod motion;
mod perform;
mod play;
mod profile;
mod roam;
mod statistics;
mod transitions;
mod windows;

// Geometry only. Runtime images are generated in the native test harness.
const GRID_A: &[u8] = include_bytes!("../../../../assets/tests/fixtures/grid-a.json");
const GRID_B: &[u8] = include_bytes!("../../../../assets/tests/fixtures/grid-b.json");

use crate::{CStr, Handle, Pack, PvFrameEx, api, pack, ptr, pv_command};
use std::sync::Arc;

struct TestPack(*mut Arc<Pack>);

impl TestPack {
    fn new(bytes: &[u8]) -> Self {
        let mut handle = ptr::null_mut();
        let mut info = pack::PvPackInfo::default();
        unsafe {
            assert_eq!(
                api::pv_pack_create(
                    bytes.as_ptr(),
                    bytes.len() as u32,
                    &mut handle,
                    &mut info,
                    ptr::null_mut(),
                    0
                ),
                0
            );
        }
        assert!(!handle.is_null());
        Self(handle)
    }

    fn open(&self, path: &CStr, mode: u32) -> Result<Handle, i32> {
        let mut ctx = ptr::null_mut();
        let status = unsafe { api::pv_open_pack_ex(path.as_ptr(), self.0, mode, &mut ctx) };
        assert_eq!(ctx.is_null(), status != 0);
        if status == 0 { Ok(ctx) } else { Err(status) }
    }
}

impl Drop for TestPack {
    fn drop(&mut self) {
        unsafe { api::pv_pack_close(self.0) };
    }
}

fn open_local() -> Handle {
    TestPack::new(pack::BUNDLED)
        .open(c":memory:", api::LOCAL)
        .unwrap()
}

fn preview(bytes: &[u8]) -> Handle {
    TestPack::new(bytes)
        .open(c":memory:", api::PREVIEW)
        .unwrap()
}

fn identity(ctx: Handle) -> api::PvIdentity {
    let mut id = api::PvIdentity::default();
    assert_eq!(unsafe { api::pv_identity(ctx, &mut id) }, 0);
    id
}

fn epoch(ctx: Handle) -> u64 {
    identity(ctx).epoch
}

fn command(ctx: Handle, kind: u32) -> i32 {
    unsafe { pv_command(ctx, epoch(ctx), kind) }
}

fn step(ctx: Handle, ms: u32) -> PvFrameEx {
    let mut frame = PvFrameEx::default();
    assert_eq!(unsafe { api::pv_step_v2(ctx, ms, &mut frame) }, 0);
    frame
}

fn tap(ctx: Handle, u: f64, v: f64) -> i32 {
    let frame = step(ctx, 0);
    unsafe {
        let ticket = api::pv_probe_touch_v2(ctx, &frame, u, v);
        if ticket == 0 {
            return api::REJECTED;
        }
        api::pv_commit_touch(ctx, ticket)
    }
}

#[test]
fn public_frame_identity_and_events_match_the_header() {
    use crate::{Event, PvFrame};
    use std::mem::{offset_of, size_of};
    assert_eq!(size_of::<PvFrame>(), 56);
    assert_eq!(size_of::<PvFrameEx>(), 88);
    assert_eq!(offset_of!(PvFrameEx, event), 72);
    assert_eq!(offset_of!(PvFrameEx, reserved), 76);
    assert_eq!(offset_of!(PvFrameEx, input_stamp), 80);
    assert_eq!(size_of::<api::PvIdentity>(), 88);
    assert_eq!(size_of::<api::PvInstanceRow>(), 184);
    assert_eq!(offset_of!(api::PvInstanceRow, nickname), 86);
    let header = include_str!("../../../contracts/pet_core.h");
    let mut codes = Vec::new();
    for line in header.lines().filter(|l| l.starts_with("#define PV_EVT_")) {
        let mut fields = line.split_ascii_whitespace().skip(1);
        let key = fields.next().unwrap().strip_prefix("PV_EVT_").unwrap();
        let code = fields
            .next()
            .unwrap()
            .strip_suffix('u')
            .unwrap()
            .parse::<u32>()
            .unwrap();
        if key == "NONE" {
            assert_eq!(code, 0);
            continue;
        }
        assert!(code > 0);
        assert!(!codes.contains(&code));
        let semantic = key.to_ascii_lowercase().replacen(
            '_',
            ".",
            if key.starts_with("ROAM_") { 2 } else { 1 },
        );
        let event = Event::parse(&semantic).expect("header key has a framework event");
        assert_eq!(event.code(), code, "{semantic}");
        codes.push(code);
    }
    assert_eq!(codes.len(), 102);
    assert_eq!(codes.len(), Event::COUNT);
    for event in Event::ALL {
        assert!(codes.contains(&event.code()));
        assert_eq!(Event::from_code(event.code()), Some(event));
    }
}

// Full hit grids used to be sampled through a fixed-atlas C helper. Exercise
// the compiled zones here and the corresponding displayed presses in C.
#[test]
fn bundled_atlas_contacts_are_mirrored_and_never_leak_into_transition_frames() {
    use crate::pack::Touch;
    let p = pack::bundled().unwrap();
    let clip = |set, left, x, y| match p.touch(set, left, x, y).unwrap() {
        Touch::Pat(b) | Touch::Part(_, b) => b.clip + 1,
        Touch::Accept(_) => panic!("coordinate lookup cannot accept an offer"),
    };
    assert_eq!(p.cells.len(), 262);
    let mut next = 0;
    for (tile, &cell) in p.cells.iter().enumerate() {
        let expected = match tile {
            46 => 0,
            146 | 158 | 170 | 182 | 194 => 94,
            _ => {
                next += 1;
                next - 1
            }
        };
        assert_eq!(cell, expected);
        if !(95..=118).contains(&tile) {
            assert_eq!(clip(0, false, 0.5, 0.44), 4);
        }
    }
    assert_eq!(next, 256);
    assert_eq!(&p.cells[259..], &[253, 254, 255]);
    assert!(p.used[255]);
    for tile in 95..=118 {
        let zones = p
            .clips
            .iter()
            .find(|c| c.frames.contains(&tile))
            .unwrap()
            .zones;
        let loaf = (103..=110).contains(&tile);
        for (x, y, expected) in [
            (0.50, if loaf { 0.54 } else { 0.22 }, 4),
            (0.50, if loaf { 0.73 } else { 0.44 }, 26),
            (
                0.50,
                if loaf { 0.89 } else { 0.74 },
                if loaf { 2 } else { 24 },
            ),
            (0.18, if loaf { 0.81 } else { 0.59 }, 25),
            (0.78, if loaf { 0.72 } else { 0.58 }, 25),
            (0.36, if loaf { 0.92 } else { 0.89 }, 2),
            (0.64, if loaf { 0.92 } else { 0.89 }, 2),
            (0.81, 0.90, 4),
            (0.76, 0.90, 4),
        ] {
            assert_eq!(clip(zones, false, x, y), expected);
            assert_eq!(clip(zones, true, 1. - x, y), expected);
        }
        if loaf {
            for x in 0..100 {
                for y in 0..100 {
                    assert_ne!(clip(zones, false, 0.01 * x as f64, 0.01 * y as f64), 24);
                }
            }
        }
    }
    for &tile in &p.path.tiles {
        assert!((207..=214).contains(&tile));
        for left in [true, false] {
            for x in 0..100 {
                for y in 0..100 {
                    assert_eq!(clip(0, left, 0.01 * x as f64, 0.01 * y as f64), 4);
                }
            }
        }
    }
}
