//! Framework events and a compiled frame sequence. A clip index is local to
//! one immutable pack. Neither event ordinals nor clip indices are ABI codes.

pub(crate) type Key = usize;

// One catalogue supplies dense pack indices, stable public codes and parser.
// Part and Manual are aggregate codes. A manifest must use their parameters.
macro_rules! events {
    ($($variant:ident = $code:literal => $name:literal,)+) => {
        #[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
        pub(crate) enum Event { $($variant,)+ }

        impl Event {
            pub const ALL: [Self; [$(Self::$variant,)+].len()] = [$(Self::$variant,)+];
            pub const COUNT: usize = Self::ALL.len();

            pub fn parse(name: &str) -> Option<Self> {
                match name {
                    $($name => Some(Self::$variant),)+
                    _ => None,
                }
            }

            pub const fn code(self) -> u32 {
                match self { $(Self::$variant => $code,)+ }
            }

            pub const fn from_code(code: u32) -> Option<Self> {
                match code {
                    $($code => Some(Self::$variant),)+
                    _ => None,
                }
            }
        }
    };
}

events! {
    Front = 1000 => "pose.base",
    Rest = 1001 => "pose.rest",
    Stand = 1002 => "pose.stand",
    Walk = 1003 => "travel.walk",
    Run = 1004 => "travel.run",
    Hold = 1005 => "drag.hold",
    Fall = 1006 => "air.fall",
    Rise = 1007 => "air.rise",
    Glide = 1008 => "air.glide",
    Land = 1009 => "land",
    Peek = 1010 => "edge.peek",
    Climb = 1011 => "edge.climb",
    Hang = 1012 => "edge.hang",
    Pat = 1013 => "touch.pat",
    Part = 1014 => "touch.part",
    Hover = 1015 => "hover.greet",
    Offer = 1016 => "invite.offer",
    Hit = 1017 => "invite.hit",
    Manual = 1018 => "manual",
    ReunionCalm = 1019 => "reunion.calm",
    ReunionPlay = 1020 => "reunion.play",
    DragCatch = 1101 => "drag.catch",
    DragUnhook = 1102 => "drag.unhook",
    DragLift = 1103 => "drag.lift",
    DragWait = 1104 => "drag.wait",
    PlaceSide = 1105 => "place.side",
    PlaceTop = 1106 => "place.top",
    ThrowUp = 1107 => "throw.up",
    ThrowLevel = 1108 => "throw.level",
    ThrowDown = 1109 => "throw.down",
    AirApex = 1110 => "air.apex",
    AirCeiling = 1111 => "air.ceiling",
    AirWallUp = 1112 => "air.wall_up",
    AirWallDown = 1113 => "air.wall_down",
    HangDrop = 1114 => "edge.hang_drop",
    LandEntry = 1115 => "land.entry",
    LandPlaceLedge = 1116 => "land.place_ledge",
    LandCatchLedge = 1117 => "land.catch_ledge",
    LandClimb = 1118 => "land.climb",
    LandHard = 1119 => "land.hard",
    LandGlide = 1120 => "land.glide",
    LandSoft = 1121 => "land.soft",
    LandThrow = 1122 => "land.throw",
    LedgeLost = 1123 => "ledge.lost",
    LedgeBlocked = 1124 => "ledge.blocked",
    LedgeAdjust = 1125 => "ledge.adjust",
    TravelTurn = 1126 => "travel.turn",
    ChatOpen = 1127 => "chat.open",
    InviteTimeout = 1128 => "invite.timeout",
    IdleLook = 1201 => "idle.look",
    IdlePlay = 1202 => "idle.play",
    IdleRest = 1203 => "idle.rest",
    IdleHop = 1204 => "idle.hop",
    IdleTidy = 1205 => "idle.tidy",
    IdleStretch = 1206 => "idle.stretch",
    IdleRoll = 1207 => "idle.roll",
    IdleWave = 1208 => "idle.wave",
    IdleSurprise = 1209 => "idle.surprise",
    ChatGreet = 1301 => "chat.greet",
    ChatAffection = 1302 => "chat.affection",
    ChatJoke = 1303 => "chat.joke",
    AnswerCozy = 1401 => "answer.cozy",
    AnswerTidy = 1402 => "answer.tidy",
    AnswerBreeze = 1403 => "answer.breeze",
    AnswerSpark = 1404 => "answer.spark",
    AnswerLook = 1405 => "answer.look",
    AnswerTap = 1406 => "answer.tap",
    AnswerGaze = 1407 => "answer.gaze",
    AnswerRest = 1408 => "answer.rest",
    AnswerSurprise = 1409 => "answer.surprise",
    AnswerHop = 1410 => "answer.hop",
    AnswerRoll = 1411 => "answer.roll",
    AnswerStretch = 1412 => "answer.stretch",
    RideLeft = 1501 => "ride.left",
    RideRight = 1502 => "ride.right",
    RideUp = 1503 => "ride.up",
    RideDown = 1504 => "ride.down",
    RideStop = 1505 => "ride.stop",
    DragSwing = 1506 => "drag.swing",
    EchoFirst = 1511 => "echo.first",
    EchoSecond = 1512 => "echo.second",
    EchoThird = 1513 => "echo.third",
    RoamFlyReady = 1601 => "roam.fly.ready",
    RoamFlyUp = 1602 => "roam.fly.up",
    RoamFlyDown = 1603 => "roam.fly.down",
    RoamHopReady = 1604 => "roam.hop.ready",
    RoamHopUp = 1605 => "roam.hop.up",
    RoamHopDown = 1606 => "roam.hop.down",
    LedgeHide = 1701 => "ledge.hide",
    LedgeReveal = 1702 => "ledge.reveal",
    LedgeBalance = 1703 => "ledge.balance",
    LedgeFish = 1704 => "ledge.fish",
    LedgeNap = 1705 => "ledge.nap",
    CornerNest = 1706 => "corner.nest",
    CrossPoint = 1711 => "cross.point",
    CrossReady = 1712 => "cross.ready",
    CrossAir = 1713 => "cross.air",
    CrossLand = 1714 => "cross.land",
    ChainPair = 1801 => "chain.pair",
    ChainRepeat = 1802 => "chain.repeat",
    BubbleLift = 1901 => "bubble.lift",
    BubblePop = 1902 => "bubble.pop",
}

impl Event {
    pub fn bubble(self) -> bool {
        matches!(self, Self::BubbleLift | Self::BubblePop)
    }

    pub fn dedicated(self) -> bool {
        self.ledge() || self.chain() || self.bubble()
    }

    pub fn chain(self) -> bool {
        matches!(self, Self::ChainPair | Self::ChainRepeat)
    }

    pub fn ledge(self) -> bool {
        matches!(self.code(), 1701..=1706 | 1711..=1714)
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub(crate) enum Fx {
    None = 0,
    Heart = 1,
    Spark = 2,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub(crate) enum Capability {
    None = 0,
    Direct = 1,
    Default = 2,
    SafePose = 3,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct Binding {
    pub clip: Key,
    pub fx: Fx,
    pub kind: Capability,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct OfferTiming {
    pub open: u64,
    pub close: u64,
    pub end: u64,
    pub hit_end: u64,
}

impl OfferTiming {
    pub fn playback(self, reduced: bool) -> Self {
        if reduced {
            Self {
                open: 0,
                close: 2800,
                end: 2800,
                hit_end: 500,
            }
        } else {
            self
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum RewardKind {
    Affection,
    Play,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct Commit {
    pub effect: Fx,
    pub reward: Option<RewardKind>,
}

#[derive(Debug, Clone, Copy)]
pub(crate) struct Join {
    pub limit: usize,
    pub fps: u64,
}

#[derive(Debug)]
pub(crate) enum Timing {
    Rate(u64),
    Ends(Vec<u64>),
}

#[derive(Debug)]
pub(crate) struct Clip {
    pub id: String,
    pub code: u32,
    pub frames: Vec<u32>,
    pub timing: Timing,
    pub duration: u64,
    pub looping: bool,
    pub reduced: u32,
    pub mirror: bool,
    pub zones: u32,
    pub pose: usize,
    pub auto_join: Option<Join>,
    pub manual_join: Option<Join>,
    pub gait: Option<Stride>,
    pub step_frames: Option<usize>,
    pub accept_window_ms: Option<[u64; 2]>,
}

/// The phase to start on for each possible final beat, and the first
/// supported beat at or after a given beat if a ledge suddenly shortens.
#[derive(Debug)]
pub(crate) struct Stride {
    pub fps: u64,
    pub phases: Vec<usize>,
    pub planted: Vec<usize>,
}

impl Clip {
    /// FPS loops do not round the length of a cycle. That would drift by
    /// one beat every few seconds at 24 fps. Explicit times use half-open
    /// intervals. The owner of the mode decides when to leave a held frame.
    pub fn beat(&self, age: u64) -> (usize, u32) {
        if !self.looping && age >= self.duration {
            return (self.frames.len() - 1, u32::MAX);
        }
        match &self.timing {
            Timing::Rate(fps) => {
                let ticks = age % 1000 * fps;
                let beat = age / 1000 * fps + ticks / 1000;
                let delay = (1000 - ticks % 1000).div_ceil(*fps);
                ((beat % self.frames.len() as u64) as usize, delay as u32)
            }
            Timing::Ends(ends) => {
                let t = age % self.duration;
                let i = ends.partition_point(|&end| end <= t);
                (i, (ends[i] - t) as u32)
            }
        }
    }

    pub fn sample(&self, age: u64) -> (u32, u32) {
        let (i, next) = self.beat(age);
        (self.frames[i], next)
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Invitation {
    Offer,
    Hit,
}
