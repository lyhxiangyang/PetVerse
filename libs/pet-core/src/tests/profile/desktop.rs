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
        ENABLED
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
