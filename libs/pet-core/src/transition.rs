//! 过渡只选原画。物理、行为截止和随机数仍由 Pet 和 Routine 推进。
use crate::action::Action;

// 两条原画在正坐相接。索引是姿势之间的分界，正趴 → 正坐 → 侧身。
const PATH: [u32; 8] = [226, 225, 224, 223, 227, 228, 229, 230];
#[derive(Clone, Copy, PartialEq)]
pub(crate) enum Pose {
    Loaf = 0,
    Front = 4,
    Side = 8,
}

impl Pose {
    pub fn of(action: Action) -> Self {
        match action {
            Action::Loaf => Self::Loaf,
            Action::Stand
            | Action::Pat
            | Action::Walk
            | Action::Run
            | Action::Look
            | Action::StarPlay
            | Action::Rest
            | Action::Pounce
            | Action::Swat => Self::Side,
            _ => Self::Front,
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
        let mut first = from as usize;
        let end = to as usize;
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
        for (i, tile) in tiles.iter_mut().enumerate().take(len) {
            // 短促动作在首拍内选帧，仍要露出动作本身的第一格。
            let offset = if keep && i == 0 {
                0
            } else {
                ((i + 1) * (count + 1)) / (len + 1) - 1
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

// 原图小跑第 2、6、7 拍（从 0 计）腾空。每一段都从支撑爪起步，
// 收尾两拍连续触地，即便宿主错过最后一个极短的尾拍也能踏稳。
fn run_phase(duration: u64) -> u64 {
    let last = (duration - 1) * 24 / 1_000;
    [0, 3, 1, 4, 5]
        .into_iter()
        .find(|offset| matches!((last + offset) % 8, 1 | 4 | 5))
        .unwrap()
}

pub(crate) fn stride(
    action: Action,
    now: u64,
    mut start: u64,
    mut end: u64,
    turn: Option<u64>,
) -> (u32, u32) {
    // 转向前收爪，经过近正面姿势才换朝向。高速下缩短静态姿势，
    // 每格滑动不超过 0.04 身位。中段始终以原画套准的 24 fps 前进。
    if let Some(pivot) = turn {
        let tick = if action == Action::Run { 16 } else { 24 };
        let enter = pivot.saturating_sub(2 * tick).max(start);
        let exit = (pivot + 2 * tick).min(end);
        if (enter..exit).contains(&now) {
            let i = (now + 2 * tick - pivot) / tick;
            return (
                [230, 227, 227, 230][i as usize],
                ((pivot + (i + 1) * tick - 2 * tick).min(exit) - now) as u32,
            );
        }
        if now < enter {
            end = enter;
        } else {
            start = exit;
        }
    }
    let age = now - start;
    let phase = if action == Action::Run {
        run_phase(end - start)
    } else {
        0
    };
    let clip = crate::action::CLIPS[action as usize - 1];
    let tile = clip.start + ((age * 24 / 1_000 + phase) % u64::from(clip.count)) as u32;
    let next = action.next_tile_ms(age).min(16).min((end - now) as u32);
    (tile, next)
}
