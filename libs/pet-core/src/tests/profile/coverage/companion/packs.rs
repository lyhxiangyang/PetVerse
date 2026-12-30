//! Non-bundled manifests can only exercise FIXTURE. PREVIEW assigns its
//! own random traits, so these checks never supply a fixed-seed witness.
use super::*;
use crate::tests::{GRID_A, GRID_B};

struct Preview(Handle);
impl Drop for Preview {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) };
    }
}

fn grid(bytes: &[u8], ability: u32, pat: bool) -> Value {
    let mut m: Value = serde_json::from_slice(bytes).unwrap();
    m["schema"] = json!(7);
    m["defaults"] = json!({});
    m.as_object_mut().unwrap().remove("zones");
    m["actions"][0].as_object_mut().unwrap().remove("zones");
    m["events"] = json!({"pose.base":"sit","idle.look":"blink"});
    if pat {
        m["events"]["touch.pat"] = json!("tap");
    }
    let clips = match ability {
        2 => vec![("bubble.lift", [0, 1]), ("bubble.pop", [2, 3])],
        4 => vec![
            ("echo.first", [0, 1]),
            ("echo.second", [2, 1]),
            ("echo.third", [3, 1]),
        ],
        _ => unreachable!(),
    };
    for (id, frames) in clips {
        m["events"][id] = json!(id);
        let ms = if ability == 2 { [80, 220] } else { [85, 75] };
        m["actions"]
            .as_array_mut()
            .unwrap()
            .push(json!({"id":id,"frames":frames,"ms":ms}));
    }
    m
}

fn fixture(bytes: &[u8], request: u32, expected: u32) {
    let pack = TestPack::new(bytes);
    let preview = Preview(pack.open(c":memory:", api::PREVIEW).unwrap());
    let ctx = preview.0;
    unsafe {
        assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
        assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
        pv_bounds(ctx, 0., 0., 1000., 720.);
    }
    let e = epoch(ctx);
    assert_eq!(send(ctx, e, 0, 2, request, None).0, api::REJECTED);
    assert_eq!(
        send(ctx, e, 0, 3, request, None),
        (
            0,
            State {
                enabled: expected,
                ..State::default()
            }
        )
    );
    assert_eq!(
        unsafe { crate::pv_roam_scene(ctx, e, 1, ptr::null(), 0) },
        0
    );
    let mut now = 0;
    let mut f = step(ctx, 0);
    loop {
        let c = read(ctx);
        assert_eq!(c.enabled, expected);
        if matches!(c.phase, BUBBLE | INVITE) {
            assert!(now >= 45_000);
            assert_eq!(
                (c.phase, f.event, f.zone_set),
                (if expected == 2 { BUBBLE } else { INVITE }, 1000, 0)
            );
            let (rc, out) = send(ctx, e, c.token, 5, 500, Some((&f, anchor(&f))));
            assert_eq!(rc, 0);
            step(ctx, 40);
            step(ctx, 500);
            assert_eq!(unsafe { api::pv_commit_touch(ctx, out.ticket) }, 0);
            if expected == 2 {
                assert_eq!((read(ctx).phase, step(ctx, 0).event), (LIFT, 1901));
            } else {
                for gap in [240, 300, 320] {
                    let frame = step(ctx, gap - 40);
                    let c = read(ctx);
                    assert_eq!(c.phase, LISTEN);
                    let (rc, t) = send(ctx, e, c.token, 5, 0, Some((&frame, anchor(&frame))));
                    assert_eq!(rc, 0);
                    step(ctx, 40);
                    assert_eq!(unsafe { api::pv_commit_touch(ctx, t.ticket) }, 0);
                }
                assert_eq!(read(ctx).phase, REPLY);
                for (gap, event) in [(300, 1511), (300, 1512), (320, 1513)] {
                    assert_eq!(step(ctx, gap).event, event);
                }
            }
            step(ctx, 1000);
            assert_eq!(read(ctx).phase, 0);
            break;
        }
        assert!(c.phase == 0 || (expected == 4 && c.phase == DEMO));
        if expected == 0 && now >= 300_000 {
            break;
        }
        assert!(now < 3_600_000, "single-capability preview never offered");
        let dt = f.base.next_ms;
        assert!(dt > 0);
        now += dt;
        f = step(ctx, dt);
    }
    println!("companion grid request={request} enabled={expected} sampled={now}");
}

#[test]
fn isolated_preview_filters_unavailable_and_untrusted_capabilities() {
    for bytes in [GRID_A, GRID_B] {
        fixture(bytes, 7, 0);
        for ability in [2, 4] {
            let pack = |pat| serde_json::to_vec(&grid(bytes, ability, pat)).unwrap();
            fixture(&pack(true), 7, ability);
            fixture(&pack(false), 7, 0);
            // Simulate failing the host's atlas support check.
            fixture(&pack(true), 7 ^ ability, 0);
        }
    }
}
