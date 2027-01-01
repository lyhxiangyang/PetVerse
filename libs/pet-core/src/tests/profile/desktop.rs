//! No real desktop, input, installation or profile. Exercise the same ABI
//! with a borrowed synthetic preview or an isolated production-format file.
use super::*;
use crate::pet::desktop::*;

struct Host(Handle);
impl Drop for Host {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) }
    }
}
impl Host {
    fn fixture(bytes: &[u8]) -> Self {
        let h = Self(preview(bytes));
        h.setup();
        h.op(FIXTURE);
        h
    }

    fn setup(&self) {
        unsafe {
            assert_eq!(pv_life_sync(self.0, T, 0, 0), 0);
            if epoch(self.0) == 0 {
                assert_eq!(pv_adopt(self.0, c"合成".as_ptr()), 0);
            }
            pv_bounds(self.0, 0., 0., 1200., 800.);
        }
        assert_eq!(command(self.0, 13), 0);
    }
    fn call(&self, op: u32, i: Option<Input>, rows: &[PvWindow]) -> Result<State, i32> {
        let mut s = State {
            options: 999,
            ..Default::default()
        };
        let status = unsafe {
            pv_desktop(
                self.0,
                epoch(self.0),
                op,
                i.as_ref().map_or(ptr::null(), ptr::from_ref),
                if rows.is_empty() {
                    ptr::null()
                } else {
                    rows.as_ptr()
                },
                rows.len() as u32,
                &mut s,
            )
        };
        if status == 0 {
            Ok(s)
        } else {
            assert_eq!(s, State::default());
            Err(status)
        }
    }
    fn op(&self, op: u32) -> State {
        self.call(op, None, &[]).unwrap()
    }
    fn sample(&self, i: Input) -> State {
        self.call(SAMPLE, Some(i), &[]).unwrap()
    }
    fn step(&self, ms: u32) -> PvFrameEx {
        step(self.0, ms)
    }
}
fn plain() -> Input {
    Input {
        flags: FRESH | READY,
        gate: 2,
        ..Default::default()
    }
}
fn rect(left: f64, top: f64, right: f64, bottom: f64) -> Rect {
    Rect {
        left,
        top,
        right,
        bottom,
    }
}
fn typing() -> Input {
    Input {
        flags: FRESH | READY | PRECISE | TYPING,
        editor: rect(250., 100., 900., 660.),
        caret: rect(810., 635., 812., 655.),
        ..plain()
    }
}

#[test]
fn k08_loss_expiry_and_recovery_require_new_evidence() {
    assert_eq!(
        (
            std::mem::size_of::<Rect>(),
            std::mem::size_of::<Input>(),
            std::mem::size_of::<State>()
        ),
        (32, 128, 88)
    );
    let h = Host::fixture(pack::BUNDLED);
    let s = h.sample(Input {
        age_ms: 100,
        ..typing()
    });
    assert_eq!(s.flags, ENABLED | SAFE | EXACT);
    assert_eq!(s.next_ms, 150);
    h.step(399);
    assert_ne!(h.op(STATE).flags & EXACT, 0);
    h.step(0);
    h.step(1);
    assert_eq!(h.op(STATE).flags, ENABLED);
    for i in [
        Input {
            age_ms: 101,
            ..typing()
        },
        Input {
            gate: 0,
            ..typing()
        },
        Input {
            gate: 3,
            ..typing()
        },
        Input::default(),
    ] {
        assert_eq!(h.sample(i).flags, ENABLED);
    }
    assert_eq!(h.sample(plain()).flags, ENABLED | SAFE);
    let risk = Input {
        flags: typing().flags | IME,
        candidate: rect(850., 669., 1090., 771.),
        ..typing()
    };
    assert_eq!(h.sample(risk).phase, AVOID);
    assert_eq!(h.step(0).flags, 0);
    let s = h.op(RESET);
    assert_eq!((s.flags, s.next_ms), (ENABLED | HIDE, 500));
    assert_eq!(h.sample(Input::default()).flags, ENABLED | HIDE);
    assert_eq!(h.sample(plain()).flags, ENABLED | SAFE);
    assert_ne!(h.step(0).flags, 0);
    assert_eq!(
        h.call(
            SAMPLE,
            Some(Input {
                caret: rect(f64::NAN, 1., 3., 4.),
                ..typing()
            }),
            &[]
        ),
        Err(-1)
    );
    assert_eq!(h.op(STATE).flags, ENABLED);
}

#[test]
fn k07_k09_a_protected_drag_and_failed_table_are_never_authority() {
    let h = Host::fixture(pack::BUNDLED);
    unsafe { pv_bounds(h.0, -1200., -50., 0., 750.) };
    assert_ne!(h.sample(plain()).flags & SAFE, 0);
    let w = PvWindow {
        id: 1,
        left: -1000.,
        top: 100.,
        right: -20.,
        bottom: 750.,
    };
    assert_eq!(
        h.call(
            SAMPLE,
            Some(Input {
                front: 1,
                ..plain()
            }),
            &[w]
        )
        .unwrap()
        .flags,
        ENABLED | HIDE
    );
    assert_eq!(h.call(SAMPLE, Some(plain()), &[w, w]), Err(-1));
    unsafe { pv_drag(h.0, -800., 654.) };
    assert_eq!(
        h.sample(Input {
            flags: FRESH | READY | RISK,
            ..plain()
        })
        .flags,
        ENABLED
    );
    h.op(RESET);
    assert_ne!(h.step(0).flags & flags::HELD, 0);
    unsafe { pv_release_2d(h.0, 0., 0.) };
    h.step(351);
    let s = h.sample(typing());
    assert!(s.quiet_ms >= 299_990);
    assert_eq!(s.flags, ENABLED);
    assert_eq!(h.step(0).base.x, -800.);
    assert_eq!(h.op(RESET).quiet_ms, s.quiet_ms);
}

#[test]
fn production_binding_rejects_precise_data_and_retains_options() {
    let file = FileDb::new();
    let path = CString::new(file.0.to_str().unwrap()).unwrap();
    let open = || {
        let h = Host(
            TestPack::new(pack::BUNDLED)
                .open(&path, api::SINGLE)
                .unwrap(),
        );
        h.setup();
        assert_eq!(h.call(FIXTURE, None, &[]), Err(-7));
        h.op(ENABLE);
        h
    };
    let h = open();
    assert_eq!(h.op(STATE).options, 15);
    assert_eq!(h.call(SAMPLE, Some(typing()), &[]), Err(-7));
    assert_eq!(
        h.call(
            SET,
            Some(Input {
                arg: 32,
                ..Default::default()
            }),
            &[]
        ),
        Err(-1)
    );
    assert_eq!(
        h.call(
            SET,
            Some(Input {
                arg: 14,
                ..Default::default()
            }),
            &[]
        )
        .unwrap()
        .options,
        14
    );
    drop(h);
    assert_eq!(open().op(STATE).options, 14);
}

impl Host {
    fn run(&self, i: Input, mut ms: u32) -> State {
        let mut s = self.sample(i);
        while ms > 0 {
            let step = ms.min(200);
            self.step(step);
            s = self.sample(i);
            ms -= step;
        }
        s
    }
    fn arg(&self, op: u32, arg: u32) -> State {
        self.call(
            op,
            Some(Input {
                arg,
                ..Default::default()
            }),
            &[],
        )
        .unwrap()
    }
}

#[test]
fn k01_to_k06_sustained_writing_looks_walks_once_and_never_follows_a_wrap() {
    for pack in [pack::BUNDLED, pack::QINGYA] {
        for size in [7, 8] {
            let h = Host::fixture(pack);
            assert_eq!(command(h.0, size), 0);
            let origin = h.step(0).base.x;
            assert_eq!(h.run(typing(), 1199).phase, 0);
            let look = h.run(typing(), 1);
            assert_eq!((look.phase, look.scene, look.token), (LOOK, WRITING, 0));
            assert_eq!(h.run(typing(), 800).phase, WALK);
            h.run(typing(), 500);
            let half = h.step(0).base.x;
            let wrap = Input {
                caret: rect(263., 622., 265., 642.),
                ..typing()
            };
            assert_eq!(h.run(wrap, 500).phase, REST);
            let seated = h.step(0).base.x;
            assert!(origin > half && half > seated);
            assert!((origin + seated - 2. * half).abs() < 0.00001);
            assert_eq!(
                h.sample(Input {
                    flags: typing().flags | BEAT,
                    ..typing()
                })
                .stage,
                5
            );
            h.run(typing(), 600);
            let pause = Input {
                flags: FRESH | READY | PRECISE | PAUSE,
                ..typing()
            };
            let glance = h.sample(pause);
            assert_eq!((glance.stage, glance.token), (4, 0));
            assert_eq!(h.sample(wrap).phase, REST);
            assert_eq!(h.run(wrap, 1200).token, 0);
            assert_eq!(h.step(0).base.x, seated);
            assert_eq!(h.sample(plain()).flags, ENABLED | SAFE);
        }
    }
}

#[test]
fn k07_to_k09_abort_in_motion_and_freshness_or_revocation_wins_over_a_beat() {
    for risk in [
        Input::default(),
        Input {
            gate: 1,
            ..typing()
        },
        Input {
            age_ms: 101,
            ..typing()
        },
        Input {
            flags: typing().flags | SECURE,
            ..typing()
        },
        Input {
            flags: typing().flags | IME,
            candidate: rect(740., 690., 940., 800.),
            ..typing()
        },
    ] {
        let h = Host::fixture(pack::BUNDLED);
        assert_eq!(h.run(typing(), 2400).phase, WALK);
        let x = h.step(0).base.x;
        let d = h.sample(risk);
        assert_eq!(d.flags, ENABLED | HIDE);
        assert_eq!(h.step(1000).base.x, x);
        assert_eq!(h.sample(plain()).flags, ENABLED | SAFE);
        assert_eq!(h.step(0).base.x, x);
    }
    let h = Host::fixture(pack::BUNDLED);
    assert_eq!(h.run(typing(), 2500).phase, WALK);
    h.step(500);
    assert_eq!(h.op(STATE).flags, ENABLED | HIDE);
    assert_eq!(h.sample(plain()).phase, 0);
    for cmd in [5, 9] {
        assert_eq!(command(h.0, cmd), 0);
        assert_eq!(h.run(typing(), 2400).flags, ENABLED);
        assert_eq!(command(h.0, cmd + 1), 0);
    }
    h.arg(SET, 0);
    assert_eq!(h.run(typing(), 3000).flags, ENABLED);
}

#[test]
fn unknown_is_stationary_and_missing_actions_are_not_safe_pose_permissions() {
    let h = Host::fixture(pack::BUNDLED);
    let x = h.step(0).base.x;
    assert_eq!(h.run(plain(), 1800).scene, NEAR);
    let rest = h.run(plain(), 900);
    assert_eq!(
        (rest.phase, rest.flags, rest.token),
        (REST, ENABLED | SAFE, 0)
    );
    assert_eq!(h.step(0).base.x, x);
    let h = Host::fixture(GRID_A);
    let x = h.step(0).base.x;
    assert_eq!(h.run(typing(), 2500).phase, REST);
    assert_eq!(h.step(0).base.x, x);
    let mut v: serde_json::Value = serde_json::from_slice(GRID_A).unwrap();
    v["events"].as_object_mut().unwrap().remove("idle.look");
    let missing = Host::fixture(&serde_json::to_vec(&v).unwrap());
    assert_eq!(missing.run(typing(), 2500).phase, 0);
}

#[test]
fn complete_three_beat_daily_stories_and_interrupt_them_without_borrowing_gestures() {
    for pack in [pack::BUNDLED, pack::QINGYA] {
        let h = Host::fixture(pack);
        let first = h.run(plain(), 7000);
        assert_eq!(first.phase, ACTIVITY);
        assert_eq!(first.stage, 1);
        assert!((TIDY..=MISHAP).contains(&first.scene));
        let mut current = first;
        for stage in [2, 3] {
            current = h.run(plain(), current.left_ms);
            assert_eq!(
                (current.phase, current.scene, current.stage),
                (ACTIVITY, first.scene, stage)
            );
            assert_eq!(current.event, h.step(0).event);
        }
        assert_eq!(h.run(plain(), current.left_ms).phase, 0);
        let mut seen = std::collections::BTreeSet::from([first.scene]);
        for _ in 0..3000 {
            let s = h.run(plain(), 200);
            if s.phase == ACTIVITY {
                seen.insert(s.scene);
            }
            if seen.len() == 5 {
                break;
            }
        }
        assert_eq!(seen.len(), 5);
        for drag in [false, true] {
            let h = Host::fixture(pack);
            assert_eq!(h.run(plain(), 7000).phase, ACTIVITY);
            if drag {
                unsafe { pv_drag(h.0, 400., 300.) }
                assert_ne!(h.step(0).flags & flags::HELD, 0);
            } else {
                assert!(tap(h.0, 0.5, 0.5) >= 0);
                assert_eq!(h.step(0).event, Event::Pat.code());
            }
            assert_eq!(h.op(STATE).phase, 0);
        }
    }
    let h = Host::fixture(GRID_A);
    h.arg(SET, DAILY);
    assert_eq!(h.run(plain(), 12000).phase, 0);
}

fn window(id: u64, x: f64, right: f64) -> PvWindow {
    PvWindow {
        id,
        left: x,
        top: 20.,
        right,
        bottom: 630.,
    }
}
impl Host {
    fn view(&self, w: PvWindow) -> State {
        self.call(
            SAMPLE,
            Some(Input {
                front: w.id,
                ..plain()
            }),
            &[w],
        )
        .unwrap()
    }
}

#[test]
fn movement_stop_and_switches_are_scoped_to_consecutive_safe_samples() {
    let h = Host::fixture(pack::BUNDLED);
    let a = window(1, 200., 800.);
    let b = window(1, 260., 860.);
    assert_eq!(h.view(a).phase, 0);
    h.step(100);
    assert_eq!(h.view(b).scene, MOVE);
    h.step(199);
    assert_eq!(h.view(b).scene, MOVE);
    h.step(1);
    assert_eq!(h.view(b).scene, STOP);
    h.step(500);
    assert_eq!(h.view(a).scene, 0);
    for (change, id) in [(0, GONE), (CLOSED, CLOSE), (MINIMIZED, SHRINK)] {
        let h = Host::fixture(pack::QINGYA);
        h.view(a);
        let s = h.sample(Input {
            flags: plain().flags | change,
            ..plain()
        });
        assert_eq!((s.phase, s.scene), (REACT, id));
    }
    let h = Host::fixture(pack::BUNDLED);
    h.view(a);
    assert_eq!(h.view(window(1, 200., 700.)).scene, SHRINK);
    let h = Host::fixture(pack::BUNDLED);
    h.view(a);
    assert_eq!(h.view(window(2, 220., 850.)).scene, SWITCH);
    assert_eq!(h.view(a).phase, 0);
    for _ in 0..25 {
        h.step(200);
        assert_eq!(h.view(a).phase, 0);
    }
    unsafe { pv_bounds(h.0, -1400., -100., -200., 680.) }
    assert_eq!(h.op(STATE).flags & SAFE, 0);
    assert_eq!(h.sample(plain()).phase, 0);
    let h = Host::fixture(pack::BUNDLED);
    unsafe { pv_bounds(h.0, 0., 0., 120., 800.) }
    assert_eq!(h.sample(plain()).scene, SPACE);
    h.op(RESET);
    h.step(3500);
    assert_eq!(command(h.0, 13), 0);
    assert_eq!(h.sample(plain()).scene, CORNER);
}

#[test]
fn stroke_and_repeat_follow_committed_pats_only() {
    for (times, scene) in [(1, STROKE), (2, REPEAT)] {
        let h = Host::fixture(pack::BUNDLED);
        h.arg(SET, ENV);
        for _ in 0..times {
            assert!(tap(h.0, 0.5, 0.1) >= 0);
            assert_ne!(h.step(40).flags & flags::PAT, 0);
        }
        assert_eq!(h.run(plain(), 1000).scene, scene);
        assert_eq!(h.run(plain(), 1000).phase, 0);
    }
    let h = Host::fixture(pack::BUNDLED);
    let displayed = h.step(0);
    unsafe {
        let t = api::pv_probe_touch_v2(h.0, &displayed, 0.5, 0.5);
        assert_ne!(t, 0);
        api::pv_cancel_touch(h.0, t);
    }
    assert_eq!(h.run(plain(), 1000).phase, 0);
}
