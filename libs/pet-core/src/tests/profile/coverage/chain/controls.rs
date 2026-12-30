use super::*;

// Every control starts with its own genuine first touch and fresh clock.
// No negative or still image can fill a missing two-beat witness.
pub(super) fn run(s: &Suite, rule: &Rule, left: bool) -> Value {
    natural_expiry(s, rule, left);
    let mut cases = Vec::new();
    for name in [
        "6000", "6001", "dismiss", "cancel", "reset", "unshown", "4999", "5000",
    ] {
        let mut h = Host::open(s, name, 19, T, T);
        // On expiry the autonomous clock may immediately pick a different
        // pose. Pause it to keep a genuinely hittable base on both sides
        // of 6000, without substituting a new frame for a past press.
        let mode = if matches!(name, "6000" | "6001" | "unshown") {
            5
        } else {
            0
        };
        let ready = start(&mut h, rule, left, mode, false);
        let receipt = if name == "unshown" {
            ready
        } else {
            present(&mut h, ready)
        };
        let remaining = h.life().reward_left_ms;
        let dt = match name {
            "6000" => 6000,
            "6001" => 6001,
            "dismiss" => 5980,
            "4999" => remaining - 1,
            "5000" => remaining,
            "unshown" => ready.left_ms,
            _ => 250,
        };
        h.advance(dt);
        let f = h.frame();
        if name == "dismiss" {
            assert_eq!(state(&h).left_ms, 20);
            assert_eq!(call(h.ctx, 3, receipt.token, None, 0), Hint::default());
            h.note("chain_dismiss", json!(20));
        }
        let ticket = Press::down(&mut h, &f, 2, [receipt.u, receipt.v], rule.to);
        match name {
            "cancel" => ticket.cancel(&mut h),
            "reset" => {
                assert_eq!(call(h.ctx, 4, 0, None, 0), Hint::default());
                h.note("chain_reset", json!(0));
                ticket.commit(&mut h, 1014);
            }
            "4999" | "5000" => ticket.commit(&mut h, rule.event),
            _ => ticket.commit(&mut h, 1014),
        }
        if name == "cancel" {
            assert_eq!(h.frame().event, 1000);
        }
        assert_eq!(
            call(h.ctx, 3, receipt.token, None, api::REJECTED),
            Hint::default()
        );
        empty(&h);
        h.note("stale_dismiss", json!(api::REJECTED));
        cases.push(h.report());
    }
    json!(cases)
}

// Keep the unpaused expiry observations in the live log. At the exact
// deadline the next autonomous action can already own the screen. Hit
// the actual visible body in that case, never the expired pose's zones.
fn natural_expiry(s: &Suite, rule: &Rule, left: bool) {
    for mode in [0, 9] {
        for elapsed in [6000, 6001] {
            let mut h = Host::open(s, "late-present", 19, T, T);
            let ready = start(&mut h, rule, left, mode, false);
            h.advance(ready.left_ms - 1);
            let last = state(&h);
            assert_eq!(
                last,
                Hint {
                    left_ms: 1,
                    ..ready
                }
            );
            assert_eq!(h.frame().base.next_ms, 1);
            let shown = present(&mut h, last);
            h.advance(5999);
            assert_eq!(
                state(&h),
                Hint {
                    left_ms: 1,
                    ..shown
                }
            );
            h.advance(elapsed - 5999);
            empty(&h);
            let frame = h.frame();
            let look = mode == 0 && elapsed == 6001;
            assert_eq!(frame.event, if look { 1201 } else { 1000 });
            let (point, event) = if look && h.book.name == "starmoon" {
                assert_eq!(frame.zone_set, 0);
                ([0.5, 0.5], 1013)
            } else {
                // Qingya's glance still carries the seated zone set.
                let clip = &h.book.source["actions"][frame.clip as usize];
                assert_eq!(
                    clip["zones"],
                    if h.book.name == "starmoon" {
                        "front"
                    } else {
                        "seated"
                    }
                );
                assert_ne!(frame.zone_set, 0);
                let [x, v] = rule.anchor.map(|p| p / 256.);
                let u = if frame.base.facing_left == 0 {
                    x
                } else {
                    1. - x
                };
                ([u, v], 1014)
            };
            let rgba = h.book.draw(&frame, Some(point));
            let ticket = unsafe { api::pv_probe_touch_v2(h.ctx, &frame, point[0], point[1]) };
            assert_ne!(ticket, 0);
            assert!(unsafe { api::pv_commit_touch(h.ctx, ticket) } >= 0);
            assert_eq!(h.frame().event, event);
            println!(
                "control {}",
                json!({"scene":h.scene,"pack":h.book.name,"size":s.size,
              "clock":if s.display {"60hz"} else {"next"},"mode":mode,"rule":rule.event,
              "left":left,"elapsed":elapsed,"drawn":frame.event,"tile":frame.physical,
              "rgba":rgba,"point":point,"committed":h.frame().event})
            );
        }
    }
}
