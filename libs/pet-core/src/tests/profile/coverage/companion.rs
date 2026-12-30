//! C-client playback from adoption to a complete autonomous scene.
//! Keep it separate from the 102-event matrix: these are new input
//! paths to existing clips. In particular, no menu action is admissible.
mod controls;
mod cross;
mod driver;
mod ground;
mod packs;

use super::*;
use crate::pet::{
    companion::{PvCompanionState as State, pv_companion, pv_companion_api_version},
    ledge::PvLedgeState as Bank,
};
use driver::Player;
use std::ptr;

// Wire values pinned independently of the implementation.
const BUBBLE: u32 = 1;
const HELD_BUBBLE: u32 = 2;
const LIFT: u32 = 3;
const POP: u32 = 4;
const DEMO: u32 = 5;
const INVITE: u32 = 6;
const HELD_INVITE: u32 = 7;
const LISTEN: u32 = 8;
const REPLY: u32 = 9;

fn send(
    ctx: Handle,
    generation: u64,
    token: u64,
    op: u32,
    arg: u32,
    press: Option<(&PvFrameEx, [f64; 2])>,
) -> (i32, State) {
    let mut out = State {
        token: 1,
        ticket: 2,
        phase: 3,
        enabled: 4,
        left_ms: 5,
        count: 6,
    };
    let (displayed, [u, v]) = press.map_or((ptr::null(), [0., 0.]), |(f, p)| (ptr::from_ref(f), p));
    let rc = unsafe { pv_companion(ctx, generation, token, op, arg, displayed, u, v, &mut out) };
    if rc != 0 {
        assert_eq!(out, State::default());
    } else {
        assert_eq!(out.token == 0, out.phase == 0);
        assert_eq!(out.ticket != 0, op == 5);
        assert!(out.phase <= REPLY && out.enabled <= 7 && out.count <= 3);
        assert_eq!(out.left_ms == 0, out.phase == 0);
        if !matches!(out.phase, DEMO | LISTEN | REPLY) {
            assert_eq!(out.count, 0);
        }
    }
    (rc, out)
}

fn read(ctx: Handle) -> State {
    let (rc, out) = send(ctx, epoch(ctx), 0, 1, 0, None);
    assert_eq!(rc, 0);
    out
}

fn anchor(frame: &PvFrameEx) -> [f64; 2] {
    [
        if frame.base.facing_left == 1 {
            0.45
        } else {
            0.55
        },
        0.72,
    ]
}

fn clock(s: &Suite) -> &'static str {
    if s.display { "60hz" } else { "next" }
}

fn replay(book: &Book) {
    assert_eq!(pv_companion_api_version(), 1);
    assert_eq!(std::mem::size_of::<State>(), 32);
    for size in [96, 104] {
        for display in [false, true] {
            let suite = Suite {
                book,
                size,
                display,
                trials: vec![],
            };
            let mut dump = String::new();
            for left in [false, true] {
                cross::journey(&suite, left, &mut dump);
                for scene in ["pop", "lift", "demo", "reply"] {
                    ground::play(&suite, scene, left, &mut dump);
                }
            }
            if let Some(dir) = std::env::var_os("PV_EVENT_COVERAGE") {
                let dir = PathBuf::from(dir).join("companion");
                assert!(dir.is_absolute());
                fs::create_dir_all(&dir).unwrap();
                let file = format!("{}-{size}-{}.jsonl", book.name, clock(&suite));
                assert_eq!(dump.lines().count(), 10);
                fs::write(dir.join(file), dump).unwrap();
            }
            controls::run(&suite);
        }
    }
}

#[test]
fn starmoon() {
    replay(&Book::new("starmoon", pack::BUNDLED));
}

#[test]
fn qingya() {
    replay(&Book::new("qingya", pack::QINGYA));
}
