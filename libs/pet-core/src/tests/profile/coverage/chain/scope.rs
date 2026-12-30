//! Pin the opt-in boundary independently of the successful pair runs.
//! A bare ENABLE, a non-starter or a pending ordinary gesture must not
//! consume an autonomous draw, suppress a hover or reset speech timing.
use super::*;
use crate::proactive::api::{PvProactiveState, pv_proactive_set, pv_proactive_state};

fn speech(h: &Host) -> PvProactiveState {
    let mut state = PvProactiveState::default();
    assert_eq!(unsafe { pv_proactive_state(h.ctx, &mut state) }, 0);
    state
}

fn ordinary(h: &mut Host) -> Vec<PvProactiveState> {
    h.face(false);
    assert_eq!(pv_proactive_set(h.ctx, epoch(h.ctx), 3), 0);
    let mut plan = vec![speech(h)];
    let star = h.book.name == "starmoon";
    let [x, y] = if star { [129.5, 110.5] } else { [134.5, 126.5] };
    let f = h.frame();
    assert_eq!(f.base.facing_left, 0);
    let point = [x / 256., y / 256.];
    h.book.draw(&f, Some(point));
    let t = unsafe { api::pv_probe_touch_v2(h.ctx, &f, point[0], point[1]) };
    assert_ne!(t, 0);
    assert_eq!(
        unsafe { api::pv_commit_touch(h.ctx, t) },
        if star { 2 } else { 0 }
    );
    assert_eq!(h.frame().event, 1014);
    plan.push(speech(h));
    // The face is not a starter. Check the very first return, before
    // even the shortest possible lease could have expired.
    h.advance(if star { 1000 } else { 1310 });
    empty(h);
    assert_eq!(h.frame().event, 1000);
    plan.push(speech(h));
    let rule = &rules(star)[0];
    let point = rule.point.map(|v| v / 256.);
    let f = h.frame();
    assert_eq!(
        unsafe { api::pv_probe_touch_v2(h.ctx, &f, -0.1, point[1]) },
        0
    );
    let pending = Press::down(h, &f, 1, point, rule.from);
    h.cmd(14);
    h.advance(199);
    assert_ne!(h.frame().flags & flags::HOVER_PENDING, 0);
    h.advance(1);
    assert_eq!(h.frame().event, 1015);
    pending.cancel(h);
    h.cmd(15);
    h.advance(60_000);
    empty(h);
    plan.push(speech(h));
    plan
}

pub(super) fn compare(s: &Suite) {
    let mut disabled = Host::open(s, "unarmed", 19, T, T);
    disabled.face(false);
    let rule = &rules(s.book.name == "starmoon")[0];
    let f = disabled.frame();
    let point = rule.point.map(|p| p / 256.);
    let ticket = Press::down(&mut disabled, &f, 1, point, rule.from);
    ticket.commit(&mut disabled, 1014);
    disabled.advance(rule.first_ms);
    empty(&disabled);
    assert_ne!(disabled.frame().flags & flags::HOVER_ELIGIBLE, 0);

    let mut legacy = Host::open(s, "legacy-off", 19, T, T);
    let mut active = Host::open(s, "enabled-inactive", 19, T, T);
    enable(&mut active);
    assert_eq!(ordinary(&mut active), ordinary(&mut legacy));
    assert_eq!(active.samples.len(), legacy.samples.len());
    let view = |s: &host::Sample| {
        let f = s.frame;
        (
            s.at, s.dt, f.base, f.event, f.clip, f.physical, f.zone_set, f.flags, s.support, s.life,
        )
    };
    for (a, b) in active.samples.iter().zip(&legacy.samples) {
        assert_eq!(view(a), view(b));
    }
    assert!(
        active
            .samples
            .iter()
            .any(|s| (1201..=1209).contains(&s.frame.event))
    );
    assert_eq!(active.life(), legacy.life());
    println!(
        "control {}",
        json!({"scene":active.scene,"pack":s.book.name,"size":s.size,
        "clock":if s.display {"60hz"} else {"next"},"matched_frames":active.samples.len()})
    );
}
