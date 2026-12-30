use super::*;

pub(super) fn drawn(h: &Host, f: &PvFrameEx, hit: Option<[f64; 2]>) -> Value {
    let b = f.base;
    assert_eq!(
        (b.action, b.adopted, b.size, f.reserved),
        (f.clip + 1, 1, h.size, 0)
    );
    assert_ne!(f.input_stamp, 0);
    if hit.is_some() {
        assert_eq!(
            (f.event, f.flags & (flags::TRANSITION | flags::TAPPABLE)),
            (1000, flags::TAPPABLE)
        );
        assert_ne!(f.zone_set, 0);
    }
    json!({"event":f.event,"clip":f.clip,"action":b.action,"tile":b.tile,"physical":f.physical,
        "zones":f.zone_set,"flags":f.flags,"left":b.facing_left,"next_ms":b.next_ms,
        "paused":b.paused,"reduced":b.reduced,"rgba":h.book.draw(f,hit)})
}

pub(super) struct Press {
    ordinal: u32,
    ticket: u64,
    epoch: u64,
    stamp: u64,
    support: u64,
}

fn reward(life: &PvLifeSnapshot) -> [u32; 4] {
    [
        life.mood,
        life.calm_habit,
        life.play_habit,
        life.reward_left_ms,
    ]
}

impl Press {
    pub fn down(h: &mut Host, f: &PvFrameEx, ordinal: u32, point: [f64; 2], part: &str) -> Self {
        let displayed = drawn(h, f, Some(point));
        let phase = state(h);
        let ticket = unsafe { api::pv_probe_touch_v2(h.ctx, f, point[0], point[1]) };
        assert_ne!(ticket, 0);
        assert_ne!(ticket, phase.token);
        empty(h);
        h.note(
            "chain_probe",
            json!({"press":ordinal,"part":part,"point":point,"frame":displayed,
            "phase":phase.phase,"remaining":phase.left_ms,"after":state(h).phase}),
        );
        Self {
            ordinal,
            ticket,
            epoch: epoch(h.ctx),
            stamp: f.input_stamp,
            support: h.support(),
        }
    }

    pub fn cancel(self, h: &mut Host) {
        let before = h.life();
        unsafe { api::pv_cancel_touch(h.ctx, self.ticket) };
        assert_eq!(
            unsafe { api::pv_commit_touch(h.ctx, self.ticket) },
            api::REJECTED
        );
        assert_eq!(h.life(), before);
        empty(h);
        h.note("chain_cancel", json!(self.ordinal));
    }

    pub fn commit(self, h: &mut Host, event: u32) {
        assert_eq!(
            (epoch(h.ctx), h.frame().input_stamp, h.support()),
            (self.epoch, self.stamp, self.support)
        );
        let before = h.life();
        let effect = unsafe { api::pv_commit_touch(h.ctx, self.ticket) };
        assert_eq!(effect, 0);
        let after = h.life();
        let earned = u32::from(before.reward_left_ms == 0);
        assert_eq!(
            reward(&after),
            [
                before.mood + 5 * earned,
                before.calm_habit + earned,
                before.play_habit,
                if earned == 1 {
                    5000
                } else {
                    before.reward_left_ms
                }
            ]
        );
        assert_eq!(h.frame().event, event);
        let reused = unsafe { api::pv_commit_touch(h.ctx, self.ticket) };
        assert_eq!(reused, api::REJECTED);
        assert_eq!(h.life(), after);
        empty(h);
        h.note(
            "chain_commit",
            json!({"press":self.ordinal,"event":h.frame().event,"effect":effect,
            "reused":reused,"before":reward(&before),"after":reward(&after)}),
        );
    }
}
