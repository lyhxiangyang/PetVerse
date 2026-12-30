//! Keep actual capabilities local. A number in the trace is the order
//! of a successful OPEN, never a token, pointer, stamp or profile ID.
use super::*;

pub(super) fn read(ctx: Handle) -> State {
    let mut state = State::default();
    assert_eq!(
        unsafe { pv_bubble(ctx, epoch(ctx), 0, 0, STATE, &mut state) },
        0
    );
    state
}

#[derive(Default)]
pub(super) struct Panels(Vec<u64>);

impl Panels {
    fn number(&self, token: u64) -> usize {
        if token == 0 {
            return 0;
        }
        self.0.iter().position(|&t| t == token).unwrap() + 1
    }

    #[track_caller]
    pub fn send(&mut self, h: &mut Host, op: u32, panel: usize, round: u32, expected: i32) {
        let token = if panel == 0 { 0 } else { self.0[panel - 1] };
        let before = (read(h.ctx), h.frame(), h.life());
        let mut out = State {
            token: 1,
            round: 1,
            phase: 1,
            size_permille: 1,
            flags: 1,
        };
        let rc = unsafe { pv_bubble(h.ctx, epoch(h.ctx), token, round, op, &mut out) };
        assert_eq!(
            rc, expected,
            "{} at {} op {op} panel {panel} round {round}",
            h.scene, h.now
        );
        let live = read(h.ctx);
        let f = h.frame();
        if rc != 0 {
            assert_eq!(out, State::default());
            assert_eq!((live, f, h.life()), before);
        } else {
            assert_eq!(out, live);
            match op {
                OPEN => {
                    assert_ne!(live.token, 0);
                    assert!(!self.0.contains(&live.token));
                    self.0.push(live.token);
                    assert_eq!((live.phase, live.round, live.size_permille), (IDLE, 0, 0));
                }
                CLOSE => assert_eq!(
                    (live.token, live.round, live.phase, live.size_permille),
                    (0, 0, CLOSED, 0)
                ),
                STATE => assert_eq!((live, f, h.life()), before),
                _ => {
                    let (phase, size) = match op {
                        BEGIN => (BLOWING, 250),
                        FIXED => (WAIT_WIND, 600),
                        RELEASE => (WAIT_WIND, before.0.size_permille),
                        WIND => (LIFTING, before.0.size_permille),
                        RESET => (IDLE, 0),
                        _ => unreachable!(),
                    };
                    let next = round + u32::from(matches!(op, BEGIN | FIXED));
                    assert_eq!(
                        (live.token, live.round, live.phase, live.size_permille),
                        (token, next, phase, size)
                    );
                }
            }
        }
        assert_eq!(
            f.event,
            match live.phase {
                LIFTING => 1901,
                POPPING => 1902,
                _ => 1000,
            }
        );
        assert_eq!(f.flags & flags::TRANSITION, 0);
        if live.phase != CLOSED {
            assert_eq!(f.flags & (flags::HOVER_PENDING | flags::HOVER_ELIGIBLE), 0);
        }
        h.note(
            "bubble",
            json!({"op":op,"panel":panel,"round":round,"rc":rc,
            "state":[self.number(live.token),live.round,live.phase,live.size_permille,live.flags],
            "event":f.event,"next_ms":f.base.next_ms}),
        );
    }

    // Check the unchanged-state read as well as the deadline reported by
    // step(0). This fixture has no competing ledge, speech or hover wake.
    #[track_caller]
    pub fn check(&mut self, h: &mut Host, phase: u32, round: u32, size: u32, next: u32) {
        let flags = match phase {
            CLOSED => CAN_OPEN,
            IDLE | READY => CAN_BLOW,
            WAIT_WIND => CAN_WIND,
            _ => 0,
        };
        self.verify(
            h,
            State {
                phase,
                round,
                size_permille: size,
                flags,
                ..State::default()
            },
            next,
        );
    }

    pub fn idle(&mut self, h: &mut Host, expired: bool, next: u32) {
        let flags = CAN_BLOW | if expired { HOLD_EXPIRED } else { 0 };
        self.verify(
            h,
            State {
                phase: IDLE,
                round: 1,
                flags,
                ..State::default()
            },
            next,
        );
    }

    #[track_caller]
    fn verify(&mut self, h: &mut Host, mut expected: State, next: u32) {
        self.send(h, STATE, 0, 0, 0);
        expected.flags |= AVAILABLE
            | if h.frame().base.reduced == 1 {
                REDUCED
            } else {
                0
            };
        if expected.phase != CLOSED {
            expected.token = *self.0.last().unwrap();
            assert_eq!(h.frame().base.next_ms, next);
        }
        assert_eq!(read(h.ctx), expected);
    }
}
