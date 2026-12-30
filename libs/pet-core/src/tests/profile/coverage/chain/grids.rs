//! Negative authority and compatibility controls, never official evidence.
//! Both schema-6 fixtures and the left-facing derivative must be refused
//! by SINGLE. Only an isolated in-memory preview can exercise their zones.
use super::*;
use crate::tests::{GRID_A, GRID_B};

struct Preview(Handle);

impl Drop for Preview {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) };
    }
}

impl Preview {
    fn open(bytes: &[u8], size: u32, flip: bool) -> Self {
        let definition = TestPack::new(bytes);
        let file = FileDb::new();
        let path = CString::new(file.0.to_str().unwrap()).unwrap();
        assert_eq!(unsafe { api::pv_pack_is_bundled(definition.0) }, 0);
        assert_eq!(definition.open(&path, api::SINGLE), Err(-12));
        assert_eq!(definition.open(&path, api::PREVIEW), Err(api::INVALID));
        assert!(!file.0.exists());
        for code in [1019, 1020].into_iter().chain(1401..=1412) {
            let mut capability = 1;
            assert_eq!(
                unsafe { api::pv_pack_capability(definition.0, code, &mut capability) },
                0
            );
            assert_eq!(capability, 0);
        }
        let ctx = definition.open(c":memory:", api::PREVIEW).unwrap();
        let h = Self(ctx);
        unsafe {
            assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
            pv_bounds(ctx, 0., 0., 1000., 720.);
        }
        if size == 104 {
            assert_eq!(command(ctx, 8), 0);
        }
        assert_eq!(command(ctx, 13), 0);
        if step(ctx, 0).base.facing_left != u32::from(flip) {
            unsafe {
                pv_drag(ctx, 420., 720. - f64::from(size));
                pv_release_2d(ctx, 320., 0.);
            }
            step(ctx, 800);
        }
        let f = step(ctx, 0);
        assert_eq!(
            (f.event, f.base.size, f.base.facing_left),
            (1000, f64::from(size), u32::from(flip))
        );
        h
    }

    fn tap(&self, u: f64, expected: i32) {
        let f = step(self.0, 0);
        let ticket = unsafe { api::pv_probe_touch_v2(self.0, &f, u, 0.375) };
        assert_ne!(ticket, 0);
        assert_eq!(unsafe { api::pv_commit_touch(self.0, ticket) }, expected);
    }
}

#[test]
fn old_grids_and_ruleless_schema_seven_keep_their_real_touch_and_hover() {
    for bytes in [GRID_A, GRID_B] {
        let mut plain: Value = serde_json::from_slice(bytes).unwrap();
        plain["schema"] = json!(7);
        for source in [bytes, &serde_json::to_vec(&plain).unwrap()] {
            for enabled in [false, true] {
                let h = Preview::open(source, 96, false);
                if enabled {
                    assert_eq!(call(h.0, 1, 0, None, 0), Hint::default());
                }
                h.tap(0.375, 0);
                assert_eq!(step(h.0, 399).event, 1014);
                assert_eq!(step(h.0, 1).event, 1000);
                assert_eq!(call(h.0, 0, 0, None, 0), Hint::default());
                assert_eq!(command(h.0, 14), 0);
                assert_ne!(step(h.0, 199).flags & flags::HOVER_PENDING, 0);
                assert_eq!(step(h.0, 1).event, 1015);
            }
        }
    }
}

#[test]
fn left_facing_shared_clip_resolves_the_closed_edge_and_either_same_named_zone() {
    // 0.3 is intentional: double reflection in source coordinates rounds
    // past the inclusive edge. Both hits are inside the grid's solid box.
    let mut m: Value = serde_json::from_slice(GRID_A).unwrap();
    m["schema"] = json!(7);
    m["facing"] = json!("left");
    m["actions"][0]["reduced"] = json!(5);
    m["zones"]["front"] = json!([
        {"part":"tip","rect":[0.2,0.25,0.3,0.5],"closed":[true,true,true,false]},
        {"part":"face","rect":[0.4,0.25,0.55,0.5]},
        {"part":"tip","rect":[0.6,0.25,0.75,0.5]}
    ]);
    m["reactions"] = json!({"shine":{"clip":"blink","fx":"spark"}});
    m["events"]["touch.part.tip"] = json!({"reaction":"shine"});
    m["chains"] = json!([
        {"from":"face","to":"tip","at":[0.3,0.375],"mark":"ring"},
        {"from":"tip","to":"tip","at":[0.65,0.375],"mark":"star"}
    ]);
    for (id, frames) in [("pair", [4, 5, 2]), ("repeat", [1, 2, 0])] {
        m["events"][format!("chain.{id}")] = json!(id);
        m["actions"].as_array_mut().unwrap().push(json!({
            "id":id, "frames":frames,"ms":[100,400,100],"reduced":frames[1]
        }));
    }
    let bytes = serde_json::to_vec(&m).unwrap();
    for size in [96, 104] {
        for flip in [false, true] {
            let x = |u: f64| if flip { 1. - u } else { u };
            for mode in [0, 5, 9] {
                for (from, fx, event, mark, anchor) in
                    [(0.5, 0, 1801, 5, 0.3), (0.3, 2, 1802, 2, 0.65)]
                {
                    let h = Preview::open(&bytes, size, flip);
                    if mode != 0 {
                        assert_eq!(command(h.0, mode), 0);
                    }
                    assert_eq!(call(h.0, 1, 0, None, 0), Hint::default());
                    h.tap(x(from), fx);
                    let first = step(h.0, 0);
                    assert_eq!((first.event, first.clip), (1014, 1));
                    let base = step(h.0, 400);
                    assert_eq!((base.event, base.base.facing_left), (1000, u32::from(flip)));
                    if mode != 0 {
                        assert_eq!(base.base.tile, 5);
                    }
                    let ready = call(h.0, 0, 0, None, 0);
                    assert_eq!(
                        (ready.phase, ready.event, ready.mark, ready.u, ready.v),
                        (1, event, mark, x(anchor), 0.375)
                    );
                    let shown = call(h.0, 2, ready.token, Some(&base), 0);
                    assert_eq!(
                        (shown.phase, shown.token, shown.left_ms),
                        (2, ready.token, 6000)
                    );
                    // Pair on the closed edge. Repeat on the other zone
                    // even though the hint was drawn over the second.
                    h.tap(x(0.3), 2);
                    assert_eq!(step(h.0, 0).event, event);
                    assert_eq!(step(h.0, 600).event, 1000);
                    assert_eq!(call(h.0, 0, 0, None, 0), Hint::default());
                }
            }
        }
    }
}
