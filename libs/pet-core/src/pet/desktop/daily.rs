//! Short stories assembled from authored bindings. Each candidate needs
//! its middle action. Missing incidental beats never strand a story.
use super::*;
use Event::*;

#[derive(Default)]
pub(super) struct Daily {
    after: u64,
    turns: usize,
    last: u32,
}

fn script(scene: u32) -> [Event; 3] {
    match scene {
        TIDY => [IdleStretch, IdleTidy, IdleLook],
        STUDY => [IdleLook, IdleWave, IdleTidy],
        GAME => [IdleHop, IdlePlay, IdleRoll],
        NAP => [IdleStretch, IdleRest, IdleLook],
        MISHAP => [IdleLook, IdleSurprise, IdleStretch],
        _ => unreachable!(),
    }
}

impl Pet {
    pub(super) fn start_daily(&mut self) {
        let d = &self.desktop;
        if d.record.options & DAILY == 0
            || d.busy()
            || d.exact
            || self.now < d.daily.after
            || self.now < 7000
            || self.now - d.since < 600
        {
            return;
        }
        let traits = self.routine.traits;
        let first = if self.routine.life.energy < 35 {
            NAP
        } else if d.record.preference() == CALM {
            STUDY
        } else if d.record.preference() == PLAY || traits.activity >= 72 {
            GAME
        } else if traits.curiosity >= 60 {
            STUDY
        } else if traits.activity < 25 {
            TIDY
        } else {
            MISHAP
        };
        let available =
            |id| self.has_motion(script(id)[1]) && (id != GAME || self.routine.life.energy >= 35);
        let start = (first - TIDY) as usize + d.daily.turns;
        let scene = (0..5)
            .map(|offset| TIDY + ((start + offset) % 5) as u32)
            .find(|&id| id != d.daily.last && available(id))
            .or_else(|| (TIDY..=MISHAP).find(|&id| available(id)));
        let daily = &mut self.desktop.daily;
        daily.after = self.now + 90_000 + u64::from(100 - traits.activity) * 500;
        let Some(scene) = scene else {
            return;
        };
        daily.turns = daily.turns.wrapping_add(1);
        daily.last = scene;
        self.daily_beat(scene, 1);
    }

    pub(super) fn daily_beat(&mut self, scene: u32, stage: u32) {
        if stage > 3 {
            match scene {
                GAME => self.routine.spend(-6, self.profile.mood),
                NAP => self.routine.spend(12, self.profile.mood),
                _ => (),
            }
            self.finish_desktop();
            return;
        }
        let mut event = script(scene)[stage as usize - 1];
        if !self.has_motion(event) {
            if stage == 1 {
                return self.daily_beat(scene, 2);
            }
            event = Front;
        }
        // Variant count affects the performance only, not selection odds.
        let variants = || self.pack.activities.iter().filter(|a| a.event == event);
        let n = variants().count();
        let key = variants()
            .nth((self.desktop.daily.turns - 1) % n.max(1))
            .map_or_else(|| self.pack.key(event), |a| a.clip);
        let ms = self.pack.clips[key]
            .duration
            .clamp(500, if stage == 2 { 3000 } else { 1500 });
        self.present_beat(scene, ACTIVITY, stage, event, ms);
        if let Some(b) = &mut self.desktop.current {
            b.clip = key;
        }
    }
}
