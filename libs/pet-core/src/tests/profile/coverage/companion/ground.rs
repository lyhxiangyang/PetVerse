//! Start at the first visible offer, including the entire three-beat
//! demonstration. The partner presses a frame that is still on screen.
use super::*;

// Choose only the initial bounds. Ordinary travel determines the flip.
pub(super) fn first<'a>(
    s: &Suite<'a>,
    scene: &str,
    bubble: bool,
    left: bool,
    capture: bool,
) -> Player<'a> {
    let seed = if bubble { 4 } else { 15 };
    let width = if left { 1000 } else { 400 };
    let mut p = Player::open(s, scene, seed, 90, width, vec![], capture);
    p.enable(true, 7);
    while p.view().c.phase == 0 {
        assert!(!matches!(p.h.frame().event, 1511..=1513 | 1901 | 1902));
        p.tick(300_000);
    }
    let v = p.view();
    assert_eq!(v.c.phase, if bubble { BUBBLE } else { DEMO });
    assert_eq!(v.f.base.facing_left, u32::from(left));
    assert!(p.h.now >= 45_000 && v.life.energy >= 40 && v.life.mind != 2);
    assert_eq!(
        (v.life.mood, v.life.play_habit, v.life.reward_left_ms),
        (85, 12, 0)
    );
    p
}

fn beats(p: &mut Player, phase: u32, start: u32, at: [u32; 3]) {
    let mut cells: [BTreeSet<_>; 3] = Default::default();
    let mut seen = [false; 3];
    let mut ends = [0; 3];
    while p.view().c.phase == phase {
        let v = p.view();
        let elapsed = p.h.now - start;
        if (1511..=1513).contains(&v.f.event) {
            let i = (v.f.event - 1511) as usize;
            assert_eq!(v.c.count, i as u32 + 1);
            if !seen[i] {
                assert!((at[i]..=at[i] + if p.h.display { 16 } else { 0 }).contains(&elapsed));
                seen[i] = true;
            }
            assert_eq!(v.f.zone_set, 0);
            cells[i].insert(v.f.physical);
            ends[i] = elapsed;
        } else {
            assert_eq!(v.f.event, 1000);
        }
        p.tick(start + at[2] + 1000);
    }
    assert_eq!(seen, [true; 3]);
    for (i, pair) in cells.iter().enumerate() {
        assert_eq!(pair.len(), 2);
        assert!(ends[i] >= at[i] + 85);
    }
}

pub(super) fn offer<'a>(
    s: &Suite<'a>,
    scene: &str,
    bubble: bool,
    left: bool,
    capture: bool,
) -> Player<'a> {
    let mut p = first(s, scene, bubble, left, capture);
    if !bubble {
        let start = p.h.now + p.view().c.left_ms - 1120;
        beats(&mut p, DEMO, start, [0, 420, 960]);
    }
    let v = p.view();
    let duration = if bubble { 4000 } else { 4500 };
    assert_eq!(v.c.phase, if bubble { BUBBLE } else { INVITE });
    assert!((duration - 16..=duration).contains(&v.c.left_ms));
    assert_eq!(v.f.event, 1000);
    assert_ne!(v.f.flags & flags::TAPPABLE, 0);
    p
}

pub(super) fn join(p: &mut Player, bubble: bool, arg: u32, debt: u32) -> u64 {
    let end = p.h.now + p.view().c.left_ms;
    p.advance(end - p.h.now - debt - 1);
    let c = p.view().c;
    assert_eq!(c.left_ms, debt + 1);
    let ticket = p.press(arg, debt);
    assert_eq!(p.h.now + 1, end);
    assert_eq!(
        p.view().c.phase,
        if bubble { HELD_BUBBLE } else { HELD_INVITE }
    );
    p.advance(600);
    p.up(ticket);
    p.advance(arg);
    assert_eq!(p.view().c.left_ms, 150 - debt);
    assert_eq!(p.commit(ticket), 0);
    assert_eq!(p.view().c.phase, if bubble { LIFT } else { LISTEN });
    ticket
}

pub(super) fn tap(p: &mut Player, gap: u32, hold: u32) -> i32 {
    p.advance(gap - hold);
    let before = p.view().c;
    assert_eq!(before.phase, LISTEN);
    let ticket = p.press(0, 0);
    assert_eq!(p.view().c.left_ms, before.left_ms);
    p.advance(hold);
    p.up(ticket);
    p.commit(ticket)
}

pub(super) fn reward(p: &Player, received: bool) {
    let life = p.h.life();
    let hit = u32::from(received);
    assert_eq!(
        (
            life.mood,
            life.calm_habit,
            life.play_habit,
            life.reward_left_ms
        ),
        (85 + 5 * hit, 0, 12 + hit, 5000 * hit)
    );
}

pub(super) fn play(s: &Suite, scene: &str, left: bool, dump: &mut String) {
    let bubble = matches!(scene, "pop" | "lift");
    let join_in = matches!(scene, "lift" | "reply");
    let mut p = offer(s, scene, bubble, left, true);
    if join_in {
        join(&mut p, bubble, 500, 80);
        reward(&p, bubble);
    } else {
        p.advance(p.view().c.left_ms);
        reward(&p, false);
    }
    if bubble {
        let (phase, event) = if join_in { (LIFT, 1901) } else { (POP, 1902) };
        let start = p.h.now;
        let f = p.h.frame();
        let clip = &s.book.source["actions"][f.clip as usize];
        let ms = clip["ms"]
            .as_array()
            .unwrap()
            .iter()
            .map(|v| v.as_u64().unwrap() as u32)
            .sum::<u32>();
        assert_eq!((p.view().c.phase, p.view().c.left_ms), (phase, ms));
        let mut cells = BTreeSet::new();
        while p.h.now < start + ms {
            let v = p.view();
            assert_eq!((v.c.phase, v.f.event, v.f.zone_set), (phase, event, 0));
            assert_eq!(v.c.left_ms, start + ms - p.h.now);
            cells.insert(v.f.physical);
            p.tick(start + ms);
        }
        assert!(cells.len() >= 2);
    } else if join_in {
        let hold = if left { [30, 40, 60] } else { [90, 100, 120] };
        for (i, gap) in [240, 300, 320].into_iter().enumerate() {
            let old = p.view().c;
            assert_eq!((old.phase, old.count), (LISTEN, i as u32));
            assert_eq!(tap(&mut p, gap, hold[i]), 0);
            assert_ne!(p.view().c.token, old.token);
            reward(&p, i == 2);
        }
        assert_eq!(p.view().c.phase, REPLY);
        let start = p.h.now;
        beats(&mut p, REPLY, start, [300, 600, 920]);
    }
    assert_eq!(p.view().c.phase, 0);
    p.advance(500);
    let life = p.h.life();
    assert_eq!(life.play_habit, 12 + u32::from(join_in));
    assert_eq!(life.mood, if join_in { 90 } else { 85 });
    p.finish(left, dump);
}
