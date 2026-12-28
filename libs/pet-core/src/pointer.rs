//! 用一次短时采样识别靠近和轻晃。落稳后只保留节拍，不记录指针轨迹。
use crate::action::Action;

const NEAR_MS: u32 = 60;
const FAR_MS: u32 = 180;
const EXPIRE_MS: u64 = 240;
const STILL_MS: u64 = 360;
const BOUT_MS: u64 = 1_200;
const MIN_STEP: f64 = 0.06;

struct Sample {
    x: f64,
    y: f64,
    at: u64,
    moved_at: u64,
    // 上一段适速移动是否远离，区分单纯离开和反向逗引。
    retreat: Option<bool>,
}

#[derive(Clone, Copy, Debug, Default)]
struct Rhythm {
    swats: u8,
    jumps: u8,
}

impl Rhythm {
    fn rest(self) -> u64 {
        match self.swats.max(self.jumps) {
            0 | 1 => 180,
            n if n % 2 == 0 => 480,
            _ => 240,
        }
    }
}

#[derive(Default)]
pub(crate) struct Pointer {
    last: Option<Sample>,
    landed: Option<u64>,
    rhythm: Rhythm,
}

impl Pointer {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    pub fn resume(&mut self, now: u64, play: Play) {
        self.landed = Some(now);
        self.rhythm = play.rhythm;
        if play.action == Action::Swat {
            self.rhythm.swats = self.rhythm.swats.saturating_add(1);
            self.rhythm.jumps = 0;
        } else {
            self.rhythm.jumps = self.rhythm.jumps.saturating_add(1);
            self.rhythm.swats = 0;
        }
    }

    pub fn expire(&mut self, now: u64) {
        if self.last.as_ref().is_some_and(|p| now - p.at > EXPIRE_MS) {
            self.last = None;
        }
        if self.landed.is_some_and(|t| now - t > BOUT_MS) {
            self.landed = None;
            self.rhythm = Rhythm::default();
        }
    }

    pub fn delay(&self, now: u64) -> u32 {
        if self.landed.is_some_and(|t| now - t < STILL_MS)
            || self
                .last
                .as_ref()
                .is_some_and(|p| now - p.moved_at < STILL_MS)
        {
            NEAR_MS
        } else {
            FAR_MS
        }
    }

    pub fn observe(
        &mut self,
        now: u64,
        (x, y): (f64, f64),
        (cx, cy): (f64, f64),
        body: f64,
    ) -> Option<Play> {
        let dx = (x - cx) / body;
        let dy = (y - cy) / body;
        let radius = dx.hypot(dy);
        if radius > 3. {
            self.clear();
            return None;
        }
        if radius < 0.7 || dx.abs().max(dy.abs()) < 0.66 {
            self.last = None;
            return None;
        }

        // 只比较绝对坐标。两点都相对当前中心算半径，窗口平移不会产生手势。
        let mut sample = Sample {
            x,
            y,
            at: now,
            moved_at: now,
            retreat: None,
        };
        let mut play = None;
        if let Some(last) = &self.last {
            let elapsed = now - last.at;
            let step = (x - last.x).hypot(y - last.y) / body;
            // 高频宿主可以多次上报同一个点。小幅移动允许积累到有效距离。
            if elapsed < 32 || (step < MIN_STEP && elapsed < 120) {
                return None;
            }
            if step < MIN_STEP {
                sample.moved_at = last.moved_at;
            }
            let speed = step * 1_000. / elapsed as f64;
            if elapsed <= EXPIRE_MS
                && (MIN_STEP..=0.9).contains(&step)
                && (0.45..=6.25).contains(&speed)
                && radius <= 1.9
                && dy <= 0.55
            {
                let previous = (last.x - cx).hypot(last.y - cy) / body;
                let retreat = radius - previous > 0.65 * step;
                sample.retreat = Some(retreat);
                if let Some(was_retreat) = last.retreat {
                    // 一个方向的连续靠近、横摆和折返都可确认。第一次单纯离开不追。
                    if !(was_retreat && retreat && self.landed.is_none())
                        && self.landed.is_none_or(|t| now - t >= self.rhythm.rest())
                    {
                        let high = dy <= -0.35 || speed >= 4.25;
                        play = Some(Play::towards(dx, dy, body, high, self.rhythm));
                    }
                }
            }
        }
        self.last = Some(sample);
        play
    }
}

/// 水平位置随核心时钟前移。高度相对脚下的地面或移动窗沿计算。
#[derive(Clone, Copy, Debug)]
pub(crate) struct Play {
    pub action: Action,
    origin: f64,
    dx: f64,
    pub rise: f64,
    pub left: bool,
    rhythm: Rhythm,
}

impl Play {
    fn towards(dx: f64, dy: f64, body: f64, high: bool, rhythm: Rhythm) -> Self {
        // 只计真正演过的动作。连拨两次后，若本次离得太近，下次有空间仍可前扑。
        let eager = rhythm.swats >= 2;
        let jump = eager || (high && !(rhythm.jumps >= 2 && dy > -0.60 && dx.abs() >= 0.8));
        let scale = if rhythm.jumps % 2 == 0 { 1. } else { 0.88 };
        let mut reach = (dx.abs() * 0.52).min(0.82) * scale;
        let mut rise = (0.44 - 0.42 * dy).clamp(0.33, 0.94) * scale;
        // 侧扑停在目标前约一个身位，给下一次轻晃留空间。头顶的指针
        // 由垂直方向避让，半格为 0.60 B，再留 0.06 B 的点击余量。
        let overhead = dx.abs() < -dy;
        if !overhead {
            let gap = if eager && !high {
                // 低处先短扑，给在同一侧往返的指针多留些距离。
                reach = reach.min(0.18);
                1.02
            } else if eager {
                0.90
            } else {
                0.96
            };
            reach = reach.min((dx.abs() - gap).max(0.));
        } else {
            rise = rise.min((-dy - 0.66).max(0.));
            if reach < 0.05 {
                reach = 0.;
            }
        }
        Self {
            action: if jump && (reach >= 0.05 || overhead) {
                Action::Chase
            } else {
                Action::Swat
            },
            origin: 0.,
            dx: dx.signum() * reach * body,
            rise: rise * body,
            left: dx < 0.,
            rhythm,
        }
    }

    pub fn forward(self) -> bool {
        self.dx != 0.
    }

    fn progress(age: u64) -> f64 {
        // 前三格蹲伏，起身加速、中段匀速、前爪着地刹停。收爪时不倒退。
        let t = (age.saturating_sub(125) as f64 / 458.).min(1.);
        if t < 0.2 {
            t * t / 0.32
        } else if t < 0.8 {
            (t - 0.1) / 0.8
        } else {
            1. - (1. - t).powi(2) / 0.32
        }
    }

    // 按当前实际横坐标约束尚未走完的路程，窗口平移不重算已经走过的部分。
    pub fn constrain(&mut self, x: f64, (left, right): (f64, f64), age: u64) -> f64 {
        let progress = Self::progress(age);
        if progress >= 1. {
            self.origin = x;
            self.dx = 0.;
            return 0.;
        }
        let wanted = self.dx * (1. - progress);
        let remaining = wanted.clamp(left - x, right - x);
        if remaining != wanted {
            self.dx = remaining / (1. - progress);
        }
        self.origin = x - self.dx * progress;
        remaining
    }

    pub fn swat(&mut self, x: f64) {
        self.action = Action::Swat;
        self.origin = x;
        self.dx = 0.;
        self.rise = 0.;
    }

    pub fn x(self, age: u64) -> f64 {
        self.origin + self.dx * Self::progress(age)
    }

    pub fn height(self, age: u64) -> f64 {
        let t = (age.saturating_sub(125) as f64 / 500.).min(1.);
        let arc = 4. * t * (1. - t);
        self.rise * arc * arc * (2. - arc)
    }
}
