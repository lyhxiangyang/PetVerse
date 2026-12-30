//! Independent, newly adopted SINGLEs. Never borrow a live round, its
//! displayed ticket or its reward budget from another case.
mod banks;
mod gates;
mod input;
use super::*;

fn log(p: &Player, case: &str, detail: Value) {
    let v = p.view();
    println!(
        "companion control {}",
        json!({
            "pack":p.h.book.name,"size":p.h.size,"display":p.h.display,"seed":p.seed,"case":case,
            "at":p.h.now,"phase":v.c.phase,"count":v.c.count,"remaining":v.c.left_ms,
            "point":v.l.phase,"support":v.support,"event":v.f.event,"physical":v.f.physical,
            "flip":v.f.base.facing_left,"play":v.life.play_habit,"reward":v.life.reward_left_ms,
            "energy":v.life.energy,"detail":detail
        })
    );
}

fn temperament(s: &Suite, left: bool) {
    for (seed, energy) in [(cross::ACTIVE, 45), (cross::CALM, 90)] {
        let mut p = cross::approach(s, seed, energy, left, false);
        let v = p.view();
        let l = v.life;
        if energy == 45 {
            assert_eq!((l.activity, l.curiosity), (84, 91));
            assert!(l.energy < 45);
        } else {
            assert_eq!((l.activity, l.curiosity), (3, 7));
            assert!(l.energy >= 45 && l.mind != 2);
        }
        assert_eq!(v.l.phase, 0);
        let until = p.h.now + 3000;
        while p.h.now < until {
            assert_eq!(p.view().l.phase, 0);
            assert_eq!(p.h.support(), v.support);
            assert!(!matches!(p.h.frame().event, 1712..=1714));
            p.tick(until);
        }
        log(
            &p,
            "point-only",
            json!({"initialEnergy":energy,"atPoint":l.energy,"A":l.activity,"C":l.curiosity,"left":left}),
        );
    }
}

pub(super) fn run(s: &Suite) {
    gates::run(s);
    banks::alone(s);
    for left in [false, true] {
        temperament(s, left);
        input::run(s, left);
        banks::run(s, left);
    }
}
