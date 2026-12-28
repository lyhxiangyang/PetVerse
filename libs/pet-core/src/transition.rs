//! 过渡只选原画。物理、行为截止和随机数仍由 Pet 和 Routine 推进。
use crate::action::{Action, CLIPS};
use crate::physics::Trip;

// 两条原画在正坐相接。索引是姿势之间的分界，正趴 → 正坐 → 侧身。
const PATH: [u32; 8] = [226, 225, 224, 223, 227, 228, 229, 230];
#[derive(Clone, Copy, PartialEq)]
pub(crate) enum Pose {
    Loaf = 0,
    LowSit = 2,
    Front = 4,
    Crouch = 7,
    Side = 8,
}

impl Pose {
    pub fn of(action: Action) -> Self {
        match action {
            // 只看首尾姿势。扑星从低趴蓄力，拍落星星后也伏在地上。
            Action::Loaf | Action::Rest | Action::Pounce => Self::Loaf,
            Action::StarPlay => Self::LowSit,
            Action::Look | Action::Swat => Self::Crouch,
            Action::Stand | Action::Pat | Action::Walk | Action::Run => Self::Side,
            _ => Self::Front,
        }
    }

    fn boundary(self, other: Self) -> usize {
        // 玩星首尾最贴近 224，从趴卧和正坐两边都经由这一格。
        if self == Self::LowSit && other == Self::Loaf {
            3
        } else {
            self as usize
        }
    }
}

#[derive(Clone, Copy, Default)]
pub(crate) struct Transition {
    tiles: [u32; 4],
    len: u64,
    fps: u64,
    start: u64,
}

impl Transition {
    // 未走完就改主意时，保留现有画面到本拍结束，按当前位置折返或接着走。
    pub fn join(
        from: Pose,
        to: Pose,
        current: Option<(u32, u32)>,
        now: u64,
        limit: usize,
        fps: u64,
    ) -> Self {
        let mut start = now;
        let mut first = from.boundary(to);
        let end = to.boundary(from);
        let mut keep = false;
        if let Some((tile, remaining)) = current {
            if let Some(index) = PATH.iter().position(|&v| v == tile) {
                first = index + usize::from(index >= end);
                let beat = 1_000_u64.div_ceil(fps);
                start = now.saturating_sub(beat.saturating_sub(u64::from(remaining)));
                keep = true;
            }
        }
        let count = first.abs_diff(end);
        let len = count.min(limit);
        let mut tiles = [0; 4];
        // 跨过正坐的长路径要先抬起下巴，再转身。走跑时只用两拍，
        // 其余情况在星尾收拢的 228 经过，避免先坐直再俯身。
        let cross = match (first.min(end), first.max(end), len) {
            (0, 8, 2) => Some([225, 229, 0, 0]),
            (0, 7, 4) => Some([225, 224, 228, 229]),
            (0, 8, 4) => Some([225, 224, 228, 230]),
            _ => None,
        };
        for (i, tile) in tiles.iter_mut().enumerate().take(len) {
            if let Some(path) = cross.filter(|_| !keep) {
                *tile = path[if first < end { i } else { len - i - 1 }];
                continue;
            }
            // 短促动作在首拍内选帧，仍要露出动作本身的第一格。
            let offset = if keep && i == 0 {
                0
            } else {
                ((i + 1) * (count + 1) + len / 2) / (len + 1) - 1
            };
            *tile = PATH[if first < end {
                first + offset
            } else {
                first - offset - 1
            }];
        }
        Self {
            tiles,
            len: len as u64,
            fps,
            start,
        }
    }

    pub fn end(self) -> u64 {
        self.start + (self.len * 1_000).div_ceil(self.fps.max(1))
    }

    pub fn sample(self, now: u64) -> Option<(u32, u32)> {
        let age = now.checked_sub(self.start)?;
        let beat = age * self.fps / 1_000;
        (beat < self.len).then(|| {
            let next = ((beat + 1) * 1_000).div_ceil(self.fps);
            (self.tiles[beat as usize], (next - age) as u32)
        })
    }
}

// 记录本段迈出第一步的时刻和支撑相位。改变窗沿宽度时只重算前方的路程。
#[derive(Clone, Copy, Debug)]
pub(crate) struct Gait {
    start: u64,
    phase: u64,
    lead_ms: u64,
}

impl Gait {
    // 高速折返的静态姿势每格最多平移 0.04 身位。
    fn tick(action: Action) -> u64 {
        if action == Action::Run { 16 } else { 21 }
    }

    pub fn cancel_entry(&mut self, now: u64) {
        self.start = self.start.min(now);
    }

    pub fn new(action: Action, start: u64, trip: Trip) -> Self {
        let end = trip.turn_at().map_or(trip.until, |pivot| {
            pivot.saturating_sub(3 * Self::tick(action))
        });
        Self::leg(action, start, end)
    }

    pub fn after_turn(action: Action, now: u64, trip: Trip) -> Self {
        Self::new(action, now + 3 * Self::tick(action), trip)
    }

    fn leg(action: Action, start: u64, end: u64) -> Self {
        // 小跑从 0 数起的 2、6、7 拍腾空。选取一拍支撑爪起步，末两拍
        // 连续触地，即便宿主错过最后一个极短的尾拍也能踏稳。
        let (phase, lead_ms) = if action == Action::Run && end > start {
            let duration = end - start;
            let last = (duration - 1) * 24 / 1_000;
            let phase = [0, 3, 1, 4, 5]
                .into_iter()
                .find(|offset| matches!((last + offset) % 8, 1 | 4 | 5))
                .unwrap();
            // 尾拍可能只剩 1 ms。最多从首拍借 8 ms，使末两拍合计至少
            // 50 ms，20 Hz 的调度也能看到触地。中途每步仍是原速 24 fps。
            let planted = (last.saturating_sub(1) * 1_000).div_ceil(24);
            (phase, (planted + 50).saturating_sub(duration).min(8))
        } else {
            (0, 0)
        };
        Self {
            start,
            phase,
            lead_ms,
        }
    }

    pub fn current(self, action: Action, now: u64, trip: Trip) -> Self {
        if let Some(pivot) = trip.turn_at().filter(|&p| now >= p) {
            Self::leg(action, pivot + 3 * Self::tick(action), trip.until)
        } else {
            self
        }
    }

    pub fn frame(self, action: Action, now: u64, trip: Trip) -> (u32, u32) {
        let tick = Self::tick(action);
        let leg = self.current(action, now, trip);
        let mut end = trip.until;
        // 进弯先收爪，星尾藏到背后时才换向。出弯的三拍也跟着当前腿段，
        // 因此途中重算窗沿不会重播转身。
        if let Some(pivot) = trip.turn_at().filter(|&p| now < p) {
            if pivot - now <= 3 * tick {
                return turn_frame(pivot - now, tick, true);
            }
            end = pivot - 3 * tick;
        }
        if now < leg.start {
            let (tile, delay) = turn_frame(leg.start - now, tick, false);
            return (tile, delay.min((end - now) as u32));
        }
        let age = now - leg.start + leg.lead_ms;
        let clip = CLIPS[action as usize - 1];
        let mut offset = (age * 24 / 1_000 + leg.phase) % u64::from(clip.count);
        // 只有窗沿突然缩短、原定落脚点消失时才需要提前踏地。
        if action == Action::Run && end - now <= u64::from(action.next_tile_ms(age)) {
            offset = match offset {
                2 => 3,
                6 | 7 => 0,
                n => n,
            };
        }
        let next = action.next_tile_ms(age).min(16).min((end - now) as u32);
        (clip.start + offset as u32, next)
    }
}

fn turn_frame(remaining: u64, tick: u64, entering: bool) -> (u32, u32) {
    let i = ((remaining - 1) / tick) as u32;
    let tile = if entering { 228 + i } else { 230 - i };
    (tile, (1 + (remaining - 1) % tick).min(16) as u32)
}
