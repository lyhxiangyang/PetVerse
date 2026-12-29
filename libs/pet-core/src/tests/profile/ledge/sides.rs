use super::*;

const FRONT: PvWindow = PvWindow {
    id: 2,
    left: 0.,
    right: 300.,
    top: 300.,
    bottom: 600.,
};

fn margins(size: u32, left: f64, right: f64) -> [PvWindow; 2] {
    let b = f64::from(size) * 5. / 6.;
    [
        PvWindow {
            right: 500. - b * (0.5 + left),
            ..FRONT
        },
        PvWindow {
            right: 500. + b * (0.5 + right),
            ..WIDE
        },
    ]
}

#[test]
fn each_real_side_hides_first_then_reveals_only_on_confirmed_reopening() {
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            for left in [true, false] {
                let h = fixture(data, size);
                let wide = [FRONT, WIDE];
                let x = 500. - f64::from(size) / 2.;
                let thin = if left {
                    margins(size, 0.15, 2.)
                } else {
                    margins(size, 2., 0.15)
                };
                place(&h, x, 360., &wide);
                sample(&h, 300, &wide);
                sample(&h, 100, &margins(size, 0.4, 0.4));
                sample(&h, 100, &thin);
                assert_eq!(sample(&h, 299, &thin).event, 1000);
                for _ in 0..8 {
                    assert_eq!(sample(&h, 0, &thin).event, 1000);
                }
                let hide = sample(&h, 1, &thin);
                assert_eq!(
                    (hide.event, hide.base.x, hide.base.facing_left),
                    (1701, x, u32::from(left))
                );
                assert_eq!(hide.zone_set, 0);
                assert_ne!(sample(&h, 90, &wide).physical, hide.physical);
                assert_eq!(sample(&h, 299, &wide).event, 1701);
                let reveal = sample(&h, 1, &wide);
                assert_eq!(
                    (reveal.event, reveal.base.x, reveal.base.facing_left),
                    (1702, x, u32::from(left))
                );
                assert_ne!(reveal.physical, h.step(100).physical);
                sample(&h, 300, &wide);
                sample(&h, 300, &wide);
                sample(&h, 100, &thin);
                assert_eq!(sample(&h, 300, &thin).event, 1000);
            }
        }
    }
}

#[test]
fn slow_hide_finishes_its_second_beat_before_a_fresh_wide_reveal() {
    let mut actor = packs::tiny(&["ledge.hide", "ledge.reveal"]);
    let hide = actor["actions"]
        .as_array_mut()
        .unwrap()
        .iter_mut()
        .find(|a| a["id"] == "ledge.hide")
        .unwrap();
    hide["frames"] = json!([1, 2, 3]);
    hide["ms"] = json!([100, 250, 250]);
    let bytes = serde_json::to_vec(&actor).unwrap();
    let wide = [FRONT, WIDE];
    let thin = margins(96, 0.15, 2.);
    for scenario in 0..5 {
        let h = fixture(&bytes, 96);
        place(&h, 452., 360., &wide);
        sample(&h, 300, &wide);
        sample(&h, 100, &thin);
        let first = sample(&h, 300, &thin);
        assert_eq!(
            (first.event, first.base.tile, first.base.next_ms),
            (1701, 1, 100)
        );
        assert_eq!(sample(&h, 1, &wide).base.tile, 1);
        assert_eq!(sample(&h, 299, &wide).base.tile, 2);
        assert_eq!(sample(&h, 1, &wide).event, 1701);
        let second = sample(&h, 48, &wide);
        assert_eq!(
            (second.event, second.base.tile, second.base.next_ms),
            (1701, 2, 1)
        );
        match scenario {
            0 => assert_eq!(sample(&h, 1, &wide).event, 1702),
            1 => assert_eq!(sample(&h, 1, &thin).event, 1701),
            2 => {
                send(&h, 0, MISS, &[]);
                assert_ne!(sample(&h, 1, &wide).event, 1702);
            }
            3 => {
                h.command(14);
                assert_ne!(sample(&h, 1, &wide).event, 1702);
            }
            _ => {
                for _ in 0..15 {
                    assert_ne!(sample(&h, 300, &thin).event, 1702);
                }
                sample(&h, 1, &wide);
                assert_ne!(sample(&h, 300, &wide).event, 1702);
            }
        }
    }
}

#[test]
fn a_second_narrow_margin_prioritizes_balance_without_granting_a_reveal() {
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            for left in [true, false] {
                let h = fixture(data, size);
                let x = 500. - f64::from(size) / 2.;
                let first = if left {
                    margins(size, 1., 0.15)
                } else {
                    margins(size, 0.15, 1.)
                };
                let both = margins(size, 0.15, 0.15);
                place(&h, x, 360., &first);
                sample(&h, 300, &first);
                sample(&h, 200, &both);
                let f = sample(&h, 300, &both);
                assert_eq!(
                    (f.event, f.base.facing_left, f.base.x),
                    (1703, u32::from(left), x)
                );
                assert_ne!(f.physical, h.step(90).physical);
                sample(&h, 300, &[FRONT, WIDE]);
                assert_eq!(sample(&h, 300, &[FRONT, WIDE]).event, 1000);
            }
        }
    }
    let h = fixture(
        &serde_json::to_vec(&packs::tiny(&["ledge.hide", "ledge.reveal"])).unwrap(),
        96,
    );
    place(&h, 452., 360., &[FRONT, WIDE]);
    sample(&h, 300, &[FRONT, WIDE]);
    let both = margins(96, 0.15, 0.15);
    sample(&h, 200, &both);
    assert_eq!(sample(&h, 300, &both).event, 1701);
}

#[test]
fn strict_thresholds_aba_z_order_translation_and_corrections_have_no_reaction() {
    let data = serde_json::to_vec(&packs::tiny(&[
        "ledge.hide",
        "ledge.reveal",
        "ledge.balance",
    ]))
    .unwrap();
    let wide = [FRONT, WIDE];
    let thin = margins(96, 0.15, 2.);
    for i in 0..14 {
        let h = fixture(&data, 96);
        let initial = match i {
            0 => margins(96, 0.65, 2.),
            1 => thin,
            2 => [WIDE, thin[0]],
            _ => wide,
        };
        place(&h, 452., 360., &initial);
        sample(&h, if i == 3 { 299 } else { 300 }, &initial);
        let mut final_rows = thin;
        match i {
            4 => final_rows = margins(96, 0.25, 2.),
            5 => {
                send(&h, 0, MISS, &[]);
            }
            6 => ready(&h, false),
            7 => {
                sample(&h, 401, &thin);
            }
            8 => {
                sample(&h, 100, &thin);
                sample(&h, 299, &wide);
            }
            9 => {
                for _ in 0..7 {
                    sample(&h, 300, &margins(96, 0.45, 2.));
                }
            }
            10 => {
                final_rows[1].left += 0.1;
            }
            11 => {
                final_rows[0].right += 13.;
            }
            12 => {
                sample(&h, 100, &thin);
                h.drag(452., 266.25);
                h.release(452., 266.25, 0., 0.);
                h.step(350);
            }
            13 => {
                sample(&h, 100, &thin);
                send(&h, 0, RESET, &[]);
            }
            _ => (),
        }
        let f = sample(&h, 100, &final_rows);
        assert!(f.event < 1700, "first {i}");
        let f = sample(&h, 300, &final_rows);
        assert!(f.event < 1700, "confirmed {i}");
        ready(&h, true);
        assert!(sample(&h, 300, &final_rows).event < 1700, "late {i}");
        assert_eq!(h.support(), 1);
    }
}

#[test]
fn micro_jitter_does_not_count_as_either_direction_or_as_an_extra_wakeup() {
    let h = fixture(
        &serde_json::to_vec(&packs::tiny(&[
            "ledge.hide",
            "ledge.reveal",
            "ledge.balance",
        ]))
        .unwrap(),
        96,
    );
    place(&h, 452., 360., &[FRONT, WIDE]);
    for k in 0..120 {
        let d = if k % 2 == 0 { 0.0001 } else { -0.0001 };
        let frame = sample(&h, 200, &margins(96, 0.25 + d, 1.2));
        assert_eq!((frame.event, frame.base.next_ms), (1000, 0));
    }
}
