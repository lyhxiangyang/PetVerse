//! No real desktop, input, installation or profile. Exercise the same ABI
//! with a borrowed synthetic preview or an isolated production-format file.
use super::*;
use crate::pet::desktop::*;
mod cadence;

struct Host(Handle);
impl Drop for Host {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) }
    }
}
impl Host {
    fn single(file: &FileDb, bytes: &[u8]) -> Self {
        let path = CString::new(file.0.to_str().unwrap()).unwrap();
        let h = Host(TestPack::new(bytes).open(&path, api::SINGLE).unwrap());
        h.setup();
        h.op(ENABLE);
        h
    }

    fn seeded(file: &FileDb, bytes: &[u8], seed: i64) -> Self {
        drop(Self::single(file, bytes));
        let db = file.connect();
        db.execute("UPDATE pet SET seed=?1", [seed]).unwrap();
        db.execute("UPDATE pet_life SET rng_state=?1", [seed])
            .unwrap();
        Self::single(file, bytes)
    }
    // Preview adoption normally supplies a random temperament. Reconstruct
    // the same synthetic seed before opt-in for identity-only comparisons.
    fn same_seed(bytes: &[u8], seed: u64) -> Self {
        let h = Self(preview(bytes));
        h.setup();
        with_session(h.0, (), |s| {
            let pet = s.pet.take().unwrap();
            let mut profile = pet.profile;
            profile.seed = seed;
            s.pet = Some(Pet::with_pack(profile, s.area, false, s.pack.clone()));
        });
        h.op(FIXTURE);
        h
    }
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
        (REST, ENABLED | SAFE | CONTEXT, 0)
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
        let file = FileDb::new();
        let h = Host::seeded(&file, pack, 19);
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
        assert_eq!(
            seen,
            std::collections::BTreeSet::from([TIDY, STUDY, GAME, NAP, MISHAP])
        );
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

impl Host {
    fn text(&self, token: u64, field: u32) -> String {
        let mut b = [0xffu8; 512];
        let n = unsafe {
            pv_desktop_text(
                self.0,
                epoch(self.0),
                token,
                field,
                0,
                b.as_mut_ptr().cast(),
                512,
            )
        } as usize;
        assert_eq!(b[n], 0);
        std::str::from_utf8(&b[..n]).unwrap().to_owned()
    }
    fn answer(&self, token: u64, op: u32) -> Result<State, i32> {
        self.call(
            op,
            Some(Input {
                token,
                ..Default::default()
            }),
            &[],
        )
    }
    fn question(&self) -> State {
        assert_ne!(self.run(plain(), 1800).flags & CONTEXT, 0);
        let q = self.op(TALK);
        assert_eq!((q.phase, q.left_ms), (QUESTION, 12000));
        assert_ne!(q.flags & CHOICES, 0);
        assert!((1..=6).contains(&q.bubble));
        assert_ne!(q.token, 0);
        for field in [LINE, LABEL_A, LABEL_B] {
            assert!(!self.text(q.token, field).is_empty());
        }
        q
    }
}

#[test]
fn explicit_context_exchange_rekeys_choices_and_stale_callbacks_cannot_close_replies() {
    for pack in [pack::BUNDLED, pack::QINGYA] {
        for op in [FIRST, SECOND] {
            let h = Host::fixture(pack);
            assert_eq!(h.call(TALK, None, &[]), Err(-7));
            let q = h.question();
            let line = h.text(q.token, LINE);
            let r = h.answer(q.token, op).unwrap();
            assert_ne!(r.token, q.token);
            assert_eq!((r.phase, r.flags & CHOICES, r.left_ms), (REPLY, 0, 4000));
            assert_eq!(r.event, h.step(0).event);
            assert_ne!(h.text(r.token, LINE), line);
            assert!(h.text(q.token, LINE).is_empty());
            assert!(h.text(r.token, LABEL_A).is_empty());
            assert_eq!(h.answer(q.token, FIRST), Err(-7));
            assert_eq!(h.answer(q.token, DISMISS), Err(-7));
            assert_eq!(h.op(STATE), r);
            assert_eq!(h.op(RESET).token, 0);
            assert_eq!(h.answer(r.token, DISMISS), Err(-7));
            assert_eq!(h.call(TALK, None, &[]), Err(-7));
            assert_eq!(command(h.0, 11), 0);
        }
    }
}

#[test]
fn decline_timeout_interruption_and_return_to_writing_never_reopen_an_offer() {
    for action in 0..5 {
        let h = Host::fixture(pack::BUNDLED);
        let q = h.question();
        match action {
            0 => {
                assert_eq!(h.run(plain(), 11999).token, q.token);
                h.step(1);
            }
            1 => {
                h.answer(q.token, DISMISS).unwrap();
            }
            2 => unsafe { pv_drag(h.0, 600., 12.) },
            3 => {
                assert_eq!(command(h.0, 5), 0);
            }
            _ => {
                h.step(500);
            }
        }
        assert_eq!(h.op(STATE).token, 0);
        assert_eq!(h.answer(q.token, SECOND), Err(-7));
        assert_eq!(h.op(STATE).flags & CHOICES, 0);
    }
    let h = Host::fixture(pack::QINGYA);
    h.run(typing(), 3500);
    assert_eq!(h.call(TALK, None, &[]), Err(-7));
    assert_ne!(
        h.sample(Input {
            flags: FRESH | READY | PRECISE | PAUSE,
            ..typing()
        })
        .flags
            & CONTEXT,
        0
    );
    let q = h.op(TALK);
    assert!(h.text(q.token, LINE).contains("走"));
    assert_eq!(h.sample(typing()).token, 0);
    assert_eq!(h.answer(q.token, FIRST), Err(-7));
    let h = Host::fixture(GRID_A);
    assert_eq!(h.run(plain(), 1800).flags & CONTEXT, 0);
}

#[test]
fn daily_dialogue_matches_the_observed_action_and_fully_expires() {
    let h = Host::fixture(pack::BUNDLED);
    let s = h.run(plain(), 7000);
    let q = h.op(TALK);
    assert_eq!(q.scene, s.scene);
    let marker = ["理", "折", "招", "梦", "一下"][(q.scene - TIDY) as usize];
    assert!(h.text(q.token, LINE).contains(marker));
    let r = h.answer(q.token, FIRST).unwrap();
    assert_eq!(h.run(plain(), 3999).token, r.token);
    h.step(1);
    assert_eq!(h.op(STATE).token, 0);
}

fn counts(s: State) -> [u32; 3] {
    [s.stars, s.leaves, s.letters]
}

#[test]
fn local_trips_bank_exactly_once_before_animation_or_answer_and_keep_without_response() {
    for pack in [pack::BUNDLED, pack::QINGYA] {
        let file = FileDb::new();
        let h = Host::single(&file, pack);
        assert_eq!(h.call(EXPLORE, None, &[]), Err(-7));
        h.sample(plain());
        let start = h.op(EXPLORE);
        assert_eq!(
            (start.phase, start.flags & PENDING, counts(start)),
            (AWAY, PENDING, [0; 3])
        );
        assert_eq!(h.call(EXPLORE, None, &[]), Err(-7));
        assert_eq!(h.run(plain(), 11999).phase, AWAY);
        let ret = h.run(plain(), 1);
        assert_eq!((ret.phase, ret.flags & PENDING), (RETURN, 0));
        let mut expected = [0; 3];
        expected[ret.gift as usize - 1] = 1;
        assert_eq!(counts(ret), expected);
        assert_eq!(h.run(plain(), 1200).phase, GIFT);
        assert_eq!(h.run(plain(), 3500).phase, KEEP);
        assert_eq!(h.run(plain(), 1300).phase, 0);
        assert_eq!(counts(h.op(STATE)), expected);
        let q = h.op(TALK);
        assert_eq!(q.scene, TRIP);
        assert!(
            h.text(q.token, LINE)
                .contains(["星星", "叶子", "信"][ret.gift as usize - 1])
        );
        assert_eq!(counts(h.answer(q.token, SECOND).unwrap()), expected);
        assert_eq!(h.answer(q.token, FIRST), Err(-7));
        drop(h);
        let h = Host::single(&file, pack);
        h.step(20000);
        assert_eq!(counts(h.op(STATE)), expected);
        assert_eq!(h.op(STATE).flags & PENDING, 0);
    }
    let h = Host::fixture(GRID_A);
    h.sample(plain());
    assert_eq!(h.call(EXPLORE, None, &[]), Err(-7));
}

#[test]
fn interrupted_crashed_and_contended_returns_do_not_lose_or_double_issue_an_item() {
    for interruption in 0..5 {
        let file = FileDb::new();
        let mut h = Host::single(&file, pack::BUNDLED);
        h.sample(plain());
        h.op(EXPLORE);
        h.step(475);
        match interruption {
            0 => {
                h.op(RESET);
                h.step(13000);
            }
            1 => {
                drop(h);
                h = Host::single(&file, pack::BUNDLED);
                assert_ne!(h.op(STATE).flags & PENDING, 0);
                assert_eq!(unsafe { pv_life_sync(h.0, T + 12000, 0, 0) }, 0);
            }
            2 => {
                let db = file.connect();
                db.execute_batch("BEGIN IMMEDIATE").unwrap();
                h.step(13000);
                let failed = h.op(STATE);
                assert_eq!(failed.flags & (DIRTY | PENDING), DIRTY | PENDING);
                assert_eq!(counts(failed), [0; 3]);
                db.execute_batch("ROLLBACK").unwrap();
                h.step(1999);
                assert_eq!(counts(h.op(STATE)), [0; 3]);
                h.step(1);
            }
            3 => {
                let stale = Host::single(&file, pack::BUNDLED);
                h.step(12000);
                stale.step(12000);
                assert_eq!(counts(stale.op(STATE)), [0; 3]);
                assert_ne!(stale.op(STATE).flags & DIRTY, 0);
            }
            _ => {
                h.arg(SET, 0);
                assert_eq!(command(h.0, 5), 0);
                h.step(12000);
            }
        }
        let after = counts(h.op(STATE));
        assert_eq!(after.into_iter().sum::<u32>(), 1);
        for _ in 0..3 {
            assert_eq!(unsafe { pv_life_sync(h.0, T + 86400000, 0, 0) }, 0);
        }
        drop(h);
        let h = Host::single(&file, pack::BUNDLED);
        h.step(12000);
        assert_eq!(counts(h.op(STATE)), after);
        assert_eq!(h.op(STATE).flags & PENDING, 0);
    }
}

#[test]
fn expedition_rejects_stale_or_uncommitted_launches_and_uses_no_real_files() {
    let file = FileDb::new();
    let h = Host::single(&file, pack::BUNDLED);
    h.sample(plain());
    let db = file.connect();
    db.execute_batch("BEGIN IMMEDIATE").unwrap();
    assert_eq!(h.call(EXPLORE, None, &[]), Err(-9));
    assert_eq!(h.op(STATE).flags & PENDING, 0);
    db.execute_batch("ROLLBACK").unwrap();
    h.op(EXPLORE);
    assert_eq!(unsafe { pv_life_sync(h.0, T - 4000, 0, 0) }, 0);
    h.step(11999);
    assert_eq!(counts(h.op(STATE)), [0; 3]);
    h.step(1);
    assert_eq!(counts(h.op(STATE)).into_iter().sum::<u32>(), 1);
    let h = Host::fixture(pack::QINGYA);
    h.run(typing(), 3000);
    assert_eq!(h.call(EXPLORE, None, &[]), Err(-7));
}

fn memory(s: State) -> [u32; 5] {
    [s.options, s.calm, s.play, s.correction, s.preference]
}

#[test]
fn memory_requires_two_explicit_grants_and_real_non_duplicate_interactions() {
    let file = FileDb::new();
    let h = Host::single(&file, pack::QINGYA);
    assert!(tap(h.0, 0.5, 0.5) >= 0);
    assert_eq!(memory(h.op(STATE)), [15, 0, 0, 0, 0]);
    assert_eq!(
        h.call(
            SET,
            Some(Input {
                arg: 63,
                ..Default::default()
            }),
            &[]
        ),
        Err(-7)
    );
    assert_eq!(
        h.call(
            CORRECT,
            Some(Input {
                arg: 1,
                ..Default::default()
            }),
            &[]
        ),
        Err(-7)
    );
    h.arg(SET, 31);
    assert!(tap(h.0, 0.5, 0.5) >= 0);
    assert_eq!(memory(h.op(STATE)), [31, 1, 0, 0, 0]);
    h.step(4999);
    assert!(tap(h.0, 0.5, 0.5) >= 0);
    assert_eq!(memory(h.op(STATE)), [31, 1, 0, 0, 0]);
    h.step(1);
    assert!(tap(h.0, 0.5, 0.5) >= 0);
    assert_eq!(memory(h.op(STATE)), [31, 2, 0, 0, 0]);
    h.step(5000);
    assert!(tap(h.0, 0.5, 0.5) >= 0);
    assert_eq!(memory(h.op(STATE)), [31, 3, 0, 0, CALM]);
    h.arg(SET, 63);
    assert_eq!(memory(h.arg(CORRECT, PLAY)), [63, 3, 0, PLAY, PLAY]);
    drop(h);
    let h = Host::single(&file, pack::QINGYA);
    assert_eq!(memory(h.op(STATE)), [63, 3, 0, PLAY, PLAY]);
    assert_eq!(h.run(plain(), 1499).phase, 0);
    assert_eq!(h.run(plain(), 1).scene, NEAR);
    let q = h.op(TALK);
    assert!(h.text(q.token, LINE).contains("记得"));
    assert_eq!(memory(h.arg(SET, 31)), [31, 3, 0, PLAY, PLAY]);
    assert!(h.text(q.token, LINE).is_empty());
    assert_eq!(h.arg(CORRECT, 0).preference, CALM);
    drop(h);
    let h = Host::single(&file, pack::QINGYA);
    assert_eq!(h.run(plain(), 2199).phase, 0);
    assert_eq!(h.run(plain(), 1).scene, NEAR);
    let q = h.op(TALK);
    assert!(!h.text(q.token, LINE).contains("记得"));
    assert_eq!(memory(h.op(FORGET)), [31, 0, 0, 0, 0]);
    h.arg(CORRECT, PLAY);
    assert_eq!(memory(h.arg(SET, 15)), [15, 0, 0, 0, 0]);
    drop(h);
    let h = Host::single(&file, pack::QINGYA);
    assert_eq!(memory(h.op(STATE)), [15, 0, 0, 0, 0]);
    assert_eq!(memory(h.arg(SET, 31)), [31, 0, 0, 0, 0]);
}

#[test]
fn earned_play_and_affection_lead_identical_seeds_to_different_reunions() {
    for (play, preference, expected) in [
        (false, CALM, Event::ReunionCalm),
        (true, PLAY, Event::ReunionPlay),
    ] {
        let file = FileDb::new();
        let h = Host::seeded(&file, pack::BUNDLED, 19);
        h.arg(SET, 31);
        for _ in 0..3 {
            assert_eq!(command(h.0, 13), 0);
            if play {
                assert_eq!(unsafe { api::pv_perform(h.0, epoch(h.0), 0) }, 0);
                for _ in 0..100 {
                    if h.step(20).flags & flags::CAN_ACCEPT != 0 {
                        break;
                    }
                }
                assert_ne!(h.step(0).flags & flags::CAN_ACCEPT, 0);
            }
            assert!(tap(h.0, 0.5, 0.5) >= 0);
            h.step(5000);
        }
        assert_eq!(h.op(STATE).preference, preference);
        assert_eq!(unsafe { pv_life_sync(h.0, T + 20000, 0, 1) }, 0);
        assert_eq!(unsafe { pv_life_sync(h.0, T + 1820000, 0, 0) }, 0);
        let mut s = h.run(plain(), 749);
        assert_ne!(s.phase, REUNION);
        h.step(1);
        s = h.op(STATE);
        assert_eq!((s.phase, s.event), (REUNION, expected.code()));
        let other = FileDb::new();
        let fresh = Host::seeded(&other, pack::BUNDLED, 19);
        assert_eq!(memory(fresh.op(STATE)), [15, 0, 0, 0, 0]);
    }
}

#[test]
fn display_permission_anniversary_and_privacy_changes_survive_reopen() {
    let file = FileDb::new();
    let h = Host::single(&file, pack::BUNDLED);
    let db = file.connect();
    let set = |arg| {
        h.call(
            SET,
            Some(Input {
                arg,
                ..Default::default()
            }),
            &[],
        )
    };
    db.execute_batch("BEGIN IMMEDIATE").unwrap();
    assert_eq!(set(31), Err(-9));
    assert_eq!(h.op(STATE).options, 15);
    db.execute_batch("ROLLBACK").unwrap();
    set(31).unwrap();
    h.arg(CORRECT, CALM);
    assert_eq!(unsafe { pv_life_sync(h.0, T + 6 * 86400000, 0, 0) }, 0);
    assert_eq!(h.sample(plain()).phase, 0);
    set(63).unwrap();
    let a = h.sample(plain());
    assert_eq!((a.phase, a.scene, a.token), (ANNIVERSARY, BOND, 0));
    assert_ne!(a.flags & CONTEXT, 0);
    drop(h);
    let h = Host::single(&file, pack::BUNDLED);
    assert_ne!(h.sample(plain()).phase, ANNIVERSARY);
    db.execute_batch("BEGIN IMMEDIATE").unwrap();
    assert_eq!(
        h.call(
            SET,
            Some(Input {
                arg: 15,
                ..Default::default()
            }),
            &[]
        ),
        Err(-9)
    );
    assert_ne!(h.op(STATE).flags & DIRTY, 0);
    assert_eq!(memory(h.op(STATE)), [15, 0, 0, 0, 0]);
    assert!(tap(h.0, 0.5, 0.5) >= 0);
    assert_eq!(memory(h.op(STATE)), [15, 0, 0, 0, 0]);
    db.execute_batch("ROLLBACK").unwrap();
    assert_eq!(unsafe { pv_life_sync(h.0, T + 6 * 86400000, 0, 8) }, 0);
    drop(h);
    let h = Host::single(&file, pack::BUNDLED);
    assert_eq!(memory(h.op(STATE)), [15, 0, 0, 0, 0]);
}

#[test]
fn identity_only_changes_are_inert_and_refused_speech_is_not_evidence() {
    let mut data: serde_json::Value = serde_json::from_slice(pack::BUNDLED).unwrap();
    data["packId"] = serde_json::json!("12345678-0123-4123-a123-123456789abc");
    data["displayName"] = serde_json::json!("合成形态");
    data["defaultName"] = serde_json::json!("虚构伙伴");
    let bytes = serde_json::to_vec(&data).unwrap();
    let run = |bytes: &[u8]| {
        let h = Host::same_seed(bytes, 19);
        h.arg(SET, 31);
        h.arg(CORRECT, CALM);
        let initial = h.run(plain(), 2200);
        let q = h.op(TALK);
        let line = h.text(q.token, LINE);
        h.run(plain(), 12000);
        assert_eq!(memory(h.op(STATE)), [31, 0, 0, CALM, CALM]);
        (initial.phase, initial.event, q.bubble, line)
    };
    assert_eq!(run(pack::BUNDLED), run(&bytes));
}

mod guard;
