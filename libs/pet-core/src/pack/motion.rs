use super::{json::*, *};
use crate::action::{Join, Stride, Timing};
use serde_json::Value;
use std::collections::{BTreeMap, BTreeSet};

pub(super) type Names<'a> = BTreeMap<&'a str, usize>;

fn indices(v: &Value, min: usize, max: usize, n: usize) -> Result<Vec<usize>> {
    list(v, min, max)?
        .iter()
        .map(|x| number(x, 0, n as u32 - 1).map(|i| i as usize))
        .collect()
}

pub(super) fn path(input: Option<&Value>, count: u32) -> Result<(Path, Names<'_>)> {
    let Some(v) = input else {
        return Ok((Path::default(), Names::new()));
    };
    let m = obj(v, &["path", "poses", "boundary", "cuts", "turnIndices"])?;
    let tiles: Vec<u32> = list(required(m, "path")?, 1, 64)?
        .iter()
        .map(|v| number(v, 0, count - 1))
        .collect::<Result<_>>()?;
    let n = tiles.len();
    let mut names = Names::new();
    let mut poses = Vec::new();
    for (name, at) in table(m, "poses", 64)?.ok_or(REFERENCE)? {
        names.insert(identifier(name)?, poses.len());
        poses.push(number(at, 0, n as u32)? as usize);
    }
    check(names.contains_key("front"), REFERENCE)?;
    let pose = |v: &Value| names.get(string(v)?).copied().ok_or(REFERENCE);
    let mut boundary = Vec::new();
    for b in optional(m, "boundary", 256)? {
        let b = obj(b, &["pose", "toward", "at"])?;
        let a = pose(required(b, "pose")?)?;
        let z = pose(required(b, "toward")?)?;
        let at = number(required(b, "at")?, 0, n as u32)? as usize;
        check(
            a != z && !boundary.iter().any(|&(x, y, _)| x == a && y == z),
            BAD,
        )?;
        boundary.push((a, z, at));
    }
    let bound = |x: usize, y: usize| {
        boundary
            .iter()
            .find(|&&(a, b, _)| a == x && b == y)
            .map_or(poses[x], |t| t.2)
    };
    let mut cuts = Vec::new();
    let mut seen = BTreeSet::new();
    for item in optional(m, "cuts", 256)? {
        let c = obj(item, &["from", "to", "limit", "indices"])?;
        let from = pose(required(c, "from")?)?;
        let to = pose(required(c, "to")?)?;
        let len = number(required(c, "limit")?, 1, 4)? as usize;
        let indices = indices(required(c, "indices")?, len, len, n)?;
        let (a, b) = (bound(from, to), bound(to, from));
        check(
            seen.insert((from.min(to), from.max(to), len))
                && indices.iter().all(|i| (a.min(b)..a.max(b)).contains(i))
                && indices
                    .windows(2)
                    .all(|p| if a < b { p[0] < p[1] } else { p[0] > p[1] }),
            BAD,
        )?;
        cuts.push(Cut { from, to, indices });
    }
    let turn = m
        .get("turnIndices")
        .map(|v| indices(v, 1, 4, n))
        .transpose()?
        .unwrap_or_default();
    Ok((
        Path {
            tiles,
            poses,
            boundary,
            cuts,
            turn,
        },
        names,
    ))
}

fn join(v: &Value, first_ms: u64) -> Result<Join> {
    let m = obj(v, &["limit", "fps"])?;
    let limit = number(required(m, "limit")?, 1, 4)? as usize;
    let fps = u64::from(number(required(m, "fps")?, 1, 120)?);
    check(
        (1000 * limit as u64).div_ceil(fps) < first_ms,
        Error(-6, "join obscures first frame"),
    )?;
    Ok(Join { limit, fps })
}

fn stride(v: &Value, len: usize, fps: u64) -> Result<Stride> {
    let g = obj(v, &["startOrder"])?;
    let order = indices(required(g, "startOrder")?, 1, len, len)?;
    let mut support = vec![false; len];
    for &i in &order {
        check(!support[i], BAD)?;
        support[i] = true;
    }
    let mut phases = Vec::with_capacity(len);
    let mut planted = Vec::with_capacity(len);
    for r in 0..len {
        let phase = order
            .iter()
            .copied()
            .find(|&i| support[(r + i) % len] && support[(r + i + len - 1) % len]);
        phases.push(phase.ok_or(Error(-6, "gait has no planted phase"))?);
        planted.push(
            (r..r + len)
                .map(|i| i % len)
                .find(|&i| support[i])
                .ok_or(BAD)?,
        );
    }
    Ok(Stride {
        fps,
        phases,
        planted,
    })
}

pub(super) fn clips(
    actions: &[Value],
    count: u32,
    poses: &Names,
    zones: &Names,
) -> Result<Vec<Clip>> {
    let mut result = Vec::with_capacity(actions.len());
    let mut total = 0;
    for (i, a) in actions.iter().enumerate() {
        let m = obj(
            a,
            &[
                "id",
                "frames",
                "fps",
                "ms",
                "loop",
                "reduced",
                "mirror",
                "zones",
                "pose",
                "autoJoin",
                "manualJoin",
                "gait",
                "stepFrames",
                "acceptWindowMs",
            ],
        )?;
        let id = identifier(string(required(m, "id")?)?)?.to_owned();
        let frames = list(required(m, "frames")?, 1, 4096)?;
        total += frames.len();
        check(total <= 65536, LIMIT)?;
        let frames: Vec<u32> = frames
            .iter()
            .map(|v| number(v, 0, count - 1))
            .collect::<Result<_>>()?;
        let len = frames.len();
        let (timing, duration, first_ms) = match (m.get("fps"), m.get("ms")) {
            (Some(rate), None) => {
                let fps = u64::from(number(rate, 1, 120)?);
                (
                    Timing::Rate(fps),
                    (len as u64 * 1000).div_ceil(fps),
                    1000u64.div_ceil(fps),
                )
            }
            (None, Some(times)) => {
                let mut ends = Vec::with_capacity(len);
                let mut total = 0;
                for t in list(times, len, len)? {
                    total += u64::from(number(t, 1, 60000)?);
                    ends.push(total);
                }
                let first = ends[0];
                (Timing::Ends(ends), total, first)
            }
            _ => return Err(Error(-6, "actions require exactly one of fps and ms")),
        };
        check(duration <= 60000, LIMIT)?;
        let looping = m.get("loop").map_or(Ok(false), boolean)?;
        let reduced = m
            .get("reduced")
            .map_or(Ok(frames[0]), |v| number(v, 0, count - 1))?;
        let mirror = match choice(m, "mirror", "follow")? {
            "follow" => true,
            "never" => false,
            _ => return Err(BAD),
        };
        let zone_set = if let Some(v) = m.get("zones") {
            *zones.get(string(v)?).ok_or(REFERENCE)? as u32
        } else {
            0
        };
        let pose = if poses.is_empty() {
            check(
                !["pose", "autoJoin", "manualJoin"]
                    .iter()
                    .any(|k| m.contains_key(*k)),
                REFERENCE,
            )?;
            0
        } else {
            *poses.get(choice(m, "pose", "front")?).ok_or(REFERENCE)?
        };
        let auto_join = m.get("autoJoin").map(|v| join(v, first_ms)).transpose()?;
        let manual_join = m.get("manualJoin").map(|v| join(v, first_ms)).transpose()?;
        let gait = match (m.get("gait"), &timing, looping) {
            (None, _, _) => None,
            (Some(v), Timing::Rate(fps), true) => Some(stride(v, len, *fps)?),
            _ => return Err(BAD),
        };
        let step_frames = if let Some(value) = m.get("stepFrames") {
            let n = number(value, 2, len as u32)? as usize;
            check(
                looping && matches!(timing, Timing::Rate(_)) && len % n == 0,
                Error(
                    -6,
                    "stepFrames needs a looping fps clip with complete groups",
                ),
            )?;
            Some(n)
        } else {
            None
        };
        let accept_window_ms = if let Some(v) = m.get("acceptWindowMs") {
            let window = list(v, 2, 2)?;
            let open = u64::from(number(&window[0], 0, 6000)?);
            let close = u64::from(number(&window[1], 0, 6000)?);
            check(
                !looping && open + 800 <= close && close <= duration && duration <= 6000,
                Error(-6, "invalid invitation window"),
            )?;
            Some([open, close])
        } else {
            None
        };
        result.push(Clip {
            id,
            code: i as u32 + 1,
            frames,
            timing,
            duration,
            looping,
            reduced,
            mirror,
            zones: zone_set,
            pose,
            auto_join,
            manual_join,
            gait,
            step_frames,
            accept_window_ms,
        });
    }
    Ok(result)
}
