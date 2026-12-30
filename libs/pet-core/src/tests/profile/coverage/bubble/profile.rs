//! Compare only public, observable state across play and an actual
//! close/reopen. Quiet time and ordinary rest still use the awake clock.
use super::*;
use crate::proactive::api::{PvProactiveState, pv_proactive_set, pv_proactive_state};
use crate::tests::profile::name;

pub(super) struct Profile {
    owner: api::PvIdentity,
    before: PvLifeSnapshot,
    at: u32,
    reduced: u32,
    options: u32,
}

impl Profile {
    pub fn start(h: &mut Host, fixed: bool) -> Self {
        h.sync(0);
        let owner = identity(h.ctx);
        let options = if fixed { 3 } else { 0 };
        if fixed {
            assert_eq!(pv_proactive_set(h.ctx, owner.epoch, options), 0);
            h.note("proactive_set", json!(options));
        }
        let before = h.life();
        assert!((299_000..300_000).contains(&before.quiet_left_ms));
        let profile = Self {
            owner,
            before,
            at: h.now,
            reduced: h.frame().base.reduced,
            options,
        };
        profile.verify(h);
        profile
    }

    fn verify(&self, h: &mut Host) {
        assert_eq!(identity(h.ctx), self.owner);
        assert_eq!(name(h.ctx), "合成");
        let mut count = 0;
        assert_eq!(
            unsafe { api::pv_list_instances(h.ctx, std::ptr::null_mut(), 0, &mut count) },
            0
        );
        assert_eq!(count, 1);
        let f = h.frame().base;
        assert_eq!(
            (f.size, f.adopted, f.paused, f.reduced),
            (h.size, 1, 0, self.reduced)
        );
        let mut pro = PvProactiveState::default();
        assert_eq!(unsafe { pv_proactive_state(h.ctx, &mut pro) }, 0);
        assert_eq!(
            (pro.options, pro.saved_options, pro.phase),
            (self.options, self.options, 0)
        );
        let quiet = self.before.quiet_left_ms - (h.now - self.at);
        let credit = if self.reduced == 0 {
            (300_000 - quiet) / 2000
        } else {
            0
        };
        let l = h.life();
        assert_eq!(
            l,
            PvLifeSnapshot {
                quiet_left_ms: quiet,
                energy: self.before.energy + credit,
                ..self.before
            }
        );
        h.note(
            "profile",
            json!({
                "same_identity":identity(h.ctx)==self.owner,"count":count,
                "settings":[f.size,f.paused,f.reduced,pro.options,pro.saved_options],
                "life":[l.days,l.phase,l.activity,l.curiosity,l.mood,l.energy,l.calm_habit,
                        l.play_habit,l.mind,l.flags,l.quiet_left_ms,l.reward_left_ms]
            }),
        );
    }

    pub fn finish(self, h: &mut Host) {
        h.sync(0);
        self.verify(h);
        h.restart();
        self.verify(h);
        let state = read(h.ctx);
        assert_eq!(
            (state.token, state.round, state.phase, state.size_permille),
            (0, 0, CLOSED, 0)
        );
        h.note(
            "panel_after_restart",
            json!([state.round, state.phase, state.size_permille]),
        );
    }
}
