//! Resolve both ends once. The part index survives clip sharing, repeated
//! rectangles and a first hit on a posture other than pose.base.
use super::*;
use Event::{ChainPair, ChainRepeat, Front};

// Each of the at most 64 ordered rectangles contributes one bit. Test each
// exact edge and the open interval after it, then intersect the two axes.
// Only the first rectangle at a point wins, even if it has no binding.
pub(super) fn winners(group: &[Zone]) -> u64 {
    let masks = |axis| {
        let mut edges = vec![0., 1.];
        for zone in group {
            edges.extend([zone.rect[axis], zone.rect[axis + 2]]);
        }
        edges.sort_by(f64::total_cmp);
        edges.dedup();
        let mut masks = Vec::new();
        for pair in edges.windows(2) {
            for x in [pair[0], (pair[0] + pair[1]) / 2.] {
                if x >= pair[1] {
                    continue;
                }
                let mut mask = 0u64;
                for (i, zone) in group.iter().enumerate() {
                    if zone.spans(axis, x, false) {
                        mask |= 1 << i;
                    }
                }
                masks.push(mask);
            }
        }
        masks
    };
    let (xs, ys) = (masks(0), masks(1));
    let mut visible = 0;
    for x in xs {
        for y in &ys {
            let hits = x & y;
            visible |= hits & hits.wrapping_neg();
        }
    }
    visible
}

pub(super) fn compile(
    rules: Option<&Value>,
    schema: u32,
    names: &motion::Names,
    compiled: &bindings::Compiled,
    clips: &[Clip],
    zones: &[Vec<Zone>],
) -> Result<Vec<ChainRule>> {
    let bound = |event: Event| compiled.events[event as usize].is_some();
    let Some(rules) = rules else {
        check(!bound(ChainPair) && !bound(ChainRepeat), BAD)?;
        return Ok(Vec::new());
    };
    check(schema == 7, BAD)?;
    let rows = list(rules, 1, 16)?;
    let base = compiled.events[Front as usize].ok_or(REFERENCE)?;
    let set = clips[base.clip].zones.checked_sub(1).ok_or(REFERENCE)?;
    let targets = &zones[set as usize];
    let reachable = reachable_parts(compiled, clips, zones, true);
    let endpoint = |value: &Value| {
        let part = *names.get(string(value)?).ok_or(REFERENCE)?;
        let binding = compiled.parts[part].ok_or(REFERENCE)?;
        // The Part role already requires a real finite non-looping clip.
        check(
            binding.kind == Capability::Direct && reachable[part],
            REFERENCE,
        )?;
        Ok(part)
    };
    let coord = |value: &Value| value.as_f64().filter(|&n| n > 0. && n < 1.).ok_or(BAD);
    let mut result = Vec::with_capacity(rows.len());
    for row in rows {
        let rule = obj(row, &["from", "to", "mark", "at"])?;
        let from = endpoint(required(rule, "from")?)?;
        let to = endpoint(required(rule, "to")?)?;
        let mark = match string(required(rule, "mark")?)? {
            "feather" => 1,
            "star" => 2,
            "drop" => 3,
            "ripple" => 4,
            "ring" => 5,
            _ => return Err(BAD),
        };
        let at = list(required(rule, "at")?, 2, 2)?;
        let at = [coord(&at[0])?, coord(&at[1])?];
        check(
            targets
                .iter()
                .find(|z| z.contains(at[0], at[1], false))
                .is_some_and(|z| z.part == to),
            Error(-6, "chain anchor misses its target"),
        )?;
        check(
            !result.iter().any(|r: &ChainRule| r.from == from),
            Error(-6, "duplicate chain source"),
        )?;
        let event = if from == to { ChainRepeat } else { ChainPair };
        result.push(ChainRule {
            from,
            to,
            mark,
            at,
            event,
        });
    }
    for event in [ChainPair, ChainRepeat] {
        check(
            bound(event) == result.iter().any(|r| r.event == event),
            Error(-6, "incomplete chain group"),
        )?;
    }
    Ok(result)
}
