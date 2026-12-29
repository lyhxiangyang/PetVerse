//! Decode the embedded document once. No manifest or runtime path can
//! supply a document. Conditions are typed before the first scheduling pass.
use super::*;
use crate::routine::{CALM, PLAYFUL};
use serde_json::Value;

pub(super) struct Book {
    pub welcome: String,
    pub welcome_bubble: Bubble,
    pub choices: [String; 3],
    pub labels: [String; 4],
    pub help: Guide,
    pub compact: Guide,
    pub replies: [Vec<Reply>; 3],
    pub lines: Vec<Line>,
}

pub(super) struct Guide {
    pub steps: Vec<(Option<Event>, String)>,
    pub star: String,
    pub sprout: String,
    pub settings: String,
    pub preview: String,
}

fn copy(value: &Value, max: usize) -> Option<String> {
    let text = value.as_str()?;
    (!text.is_empty()
        && text.len() <= max
        && text.trim() == text
        && !text.contains(['{', '}'])
        && !text.chars().any(char::is_control))
    .then(|| text.to_owned())
}

fn guide(value: &Value, compact: bool) -> Option<Guide> {
    use Event::*;
    let mut steps = vec![(None, copy(&value["common"], 511)?)];
    for (name, event) in [
        ("pat", Some(Pat)),
        ("part", Some(Part)),
        ("offer", Some(Offer)),
        ("drag", None),
        ("glide", Some(Glide)),
        ("hang", Some(Hang)),
        ("peek", Some(Peek)),
        ("climb", Some(Climb)),
        ("manual", Some(Manual)),
    ] {
        if compact && !matches!(event, Some(Pat | Part | Offer | Manual)) {
            continue;
        }
        steps.push((event, copy(&value[name], 511)?));
    }
    let star = copy(&value["star"], 256)?;
    let sprout = copy(&value["sprout"], 256)?;
    let settings = copy(&value["settings"], 1023)?;
    let preview = copy(&value["preview"], 511)?;
    let size =
        steps.iter().map(|(_, s)| s.len()).sum::<usize>() + settings.len().max(preview.len());
    (size + star.len().max(sprout.len()) < 2048).then_some(Guide {
        steps,
        star,
        sprout,
        settings,
        preview,
    })
}

fn bubble(value: &Value) -> Option<Bubble> {
    Some(match value.as_str()? {
        "cloud" => Bubble::Cloud,
        "ears" => Bubble::Ears,
        "night" => Bubble::Night,
        "note" => Bubble::Note,
        "burst" => Bubble::Burst,
        "mist" => Bubble::Mist,
        _ => return None,
    })
}

fn replies(group: &Value, event: Event) -> Option<Vec<Reply>> {
    let rows = group.as_array()?;
    if rows.len() != REPLIES_PER_CATEGORY {
        return None;
    }
    rows.iter()
        .map(|row| {
            Some(Reply {
                text: copy(&row["text"], 511)?,
                bubble: bubble(&row["bubble"])?,
                event,
            })
        })
        .collect()
}

fn invitation(value: &Value) -> Option<Invite> {
    let accept = copy(&value["accept"], 63)?;
    let later = copy(&value["later"], 63)?;
    let name = value["event"].as_str()?;
    // Only the dedicated semantic family is callable from a YES receipt.
    if value.as_object()?.len() != 4 || accept == later || !name.starts_with("answer.") {
        return None;
    }
    Some(Invite {
        accept,
        later,
        reply: copy(&value["reply"], 511)?,
        event: Event::parse(name)?,
    })
}

fn line(row: &Value) -> Option<Line> {
    if row.as_object()?.keys().any(|k| {
        !matches!(
            k.as_str(),
            "id" | "topic"
                | "bubble"
                | "when"
                | "minDay"
                | "text"
                | "pose"
                | "mind"
                | "invite"
                | "example"
        )
    }) {
        return None;
    }
    let [b'B', tens @ b'0'..=b'9', ones @ b'0'..=b'9'] = *row["id"].as_str()?.as_bytes() else {
        return None;
    };
    let id = u32::from((tens - b'0') * 10 + ones - b'0');
    let topic = match row["topic"].as_str()? {
        "daily" => Topic::Daily,
        "affection" => Topic::Affection,
        "night" => Topic::Night,
        "secret" => Topic::Secret,
        "surprise" => Topic::Surprise,
        "quiet" => Topic::Quiet,
        "break" => Topic::Break,
        _ => return None,
    };
    let when = match row["when"].as_str()? {
        "morning" => When::Morning,
        "evening" => When::Evening,
        "settled" => When::Settled,
        "night" => When::Night,
        "break" => When::Break,
        _ => return None,
    };
    let min_day = u32::try_from(row["minDay"].as_u64()?).ok()?;
    if !(1..=64).contains(&id)
        || !matches!(min_day, 1 | 91 | 366)
        || (when == When::Night) != (topic == Topic::Night)
        || (when == When::Break) != (topic == Topic::Break)
    {
        return None;
    }
    let pose = match row.get("pose") {
        None => None,
        Some(v) => Some(match v.as_str()? {
            "base" => Event::Front,
            "rest" => Event::Rest,
            "stand" => Event::Stand,
            _ => return None,
        }),
    };
    let mind = match row.get("mind") {
        None => None,
        Some(v) => Some(match v.as_str()? {
            "calm" => CALM,
            "play" => PLAYFUL,
            _ => return None,
        }),
    };
    let invite = match row.get("invite") {
        Some(v) => Some(invitation(v)?),
        None => None,
    };
    let example = match row.get("example") {
        Some(v) => v.as_bool()?,
        None => false,
    };
    if example
        && (min_day != 1
            || invite.is_some()
            || pose.is_some()
            || mind.is_some()
            || matches!(when, When::Night | When::Break))
    {
        return None;
    }
    Some(Line {
        id,
        topic,
        when,
        min_day,
        pose,
        mind,
        bubble: bubble(&row["bubble"])?,
        text: copy(&row["text"], 511)?,
        invite,
        example,
    })
}

pub(super) fn read(document: &str) -> Option<Book> {
    let source: Value = serde_json::from_str(document).ok()?;
    let choices = source["choices"].as_array()?;
    let rows = source["proactive"]["lines"].as_array()?;
    if choices.len() != 3 || !(1..=64).contains(&rows.len()) {
        return None;
    }
    let mut lines = rows.iter().map(line).collect::<Option<Vec<_>>>()?;
    lines.sort_unstable_by_key(|line| line.id);
    if lines.windows(2).any(|pair| pair[0].id == pair[1].id) {
        return None;
    }
    for bubble in 1..=6 {
        if lines
            .iter()
            .filter(|l| l.example && l.bubble as u32 == bubble)
            .count()
            != 1
        {
            return None;
        }
    }
    let groups = &source["replies"];
    Some(Book {
        welcome: copy(&source["welcome"], 511)?,
        welcome_bubble: bubble(&source["welcomeBubble"])?,
        labels: [
            copy(&source["patLabel"], 63)?,
            copy(&source["acceptLabel"], 63)?,
            copy(&source["offerHint"], 63)?,
            copy(&source["inviteLabel"], 63)?,
        ],
        choices: [
            copy(&choices[0], 63)?,
            copy(&choices[1], 63)?,
            copy(&choices[2], 63)?,
        ],
        help: guide(&source["help"], false)?,
        compact: guide(&source["compact"], true)?,
        replies: [
            replies(&groups["greet"], Event::ChatGreet)?,
            replies(&groups["affection"], Event::ChatAffection)?,
            replies(&groups["joke"], Event::ChatJoke)?,
        ],
        lines,
    })
}
