//! Only the compiled pack can name a response clip. IDs are stable storage
//! slots, independent of array position, presentation and action numbers.
use super::*;
use crate::routine::{CALM, PLAYFUL};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(usize)]
pub(crate) enum Topic {
    Daily,
    Affection,
    Night,
    Secret,
    Surprise,
    Quiet,
    Break,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum When {
    Morning,
    Evening,
    Settled,
    Night,
    Break,
}

#[derive(Debug)]
pub(crate) struct Invite {
    pub accept: String,
    pub later: String,
    pub reply: String,
    pub clip: Key,
}

#[derive(Debug)]
pub(crate) struct Line {
    pub id: u32,
    pub topic: Topic,
    pub bubble: Bubble,
    pub when: When,
    pub pose: Option<Event>,
    pub mind: Option<u32>,
    pub min_day: u32,
    pub text: String,
    pub invite: Option<Invite>,
    pub example: bool,
}

fn copy(m: &Object, key: &'static str, max: usize) -> Result<String> {
    let s = text(string(required(m, key)?)?, max)?;
    check(!s.contains(['{', '}']), BAD)?;
    Ok(s)
}

impl Bindings<'_> {
    fn invitation(&self, v: &Value) -> Result<Invite> {
        let m = obj(v, &["accept", "later", "reply", "clip"])?;
        let accept = copy(m, "accept", 63)?;
        let later = copy(m, "later", 63)?;
        check(accept != later, BAD)?;
        let clip = self.show(m)?;
        check(
            self.clips[clip].duration <= 2000
                && ![
                    Walk, Run, Hold, Fall, Rise, Glide, Land, Peek, Climb, Hang, Offer, Hit,
                ]
                .iter()
                .any(|event| self.events[*event as usize] == Some(clip)),
            BAD,
        )?;
        Ok(Invite {
            accept,
            later,
            reply: copy(m, "reply", 511)?,
            clip,
        })
    }

    pub(super) fn proactive(&self, m: &Object) -> Result<Vec<Line>> {
        let Some(value) = m.get("proactive") else {
            return Ok(Vec::new());
        };
        let root = obj(value, &["version", "lines"])?;
        number(required(root, "version")?, 1, 1)?;
        let mut lines = Vec::new();
        let mut ids = BTreeSet::new();
        let mut samples = BTreeSet::new();
        for v in list(required(root, "lines")?, 1, 64)? {
            let row = obj(
                v,
                &[
                    "id", "topic", "bubble", "when", "pose", "mind", "minDay", "text", "invite",
                    "example",
                ],
            )?;
            let field = |key| string(required(row, key)?);
            let raw = field("id")?.as_bytes();
            let [b'B', tens @ b'0'..=b'9', ones @ b'0'..=b'9'] = *raw else {
                return Err(BAD);
            };
            let id = u32::from((tens - b'0') * 10 + ones - b'0');
            check((1..=64).contains(&id) && ids.insert(id), BAD)?;
            let topic = match field("topic")? {
                "daily" => Topic::Daily,
                "affection" => Topic::Affection,
                "night" => Topic::Night,
                "secret" => Topic::Secret,
                "surprise" => Topic::Surprise,
                "quiet" => Topic::Quiet,
                "break" => Topic::Break,
                _ => return Err(BAD),
            };
            let when = match field("when")? {
                "morning" => When::Morning,
                "evening" => When::Evening,
                "settled" => When::Settled,
                "night" => When::Night,
                "break" => When::Break,
                _ => return Err(BAD),
            };
            check(
                (when == When::Night) == (topic == Topic::Night)
                    && (when == When::Break) == (topic == Topic::Break)
                    // These stable slots carry extra consent. A renamed
                    // topic must not silently turn them into daily lines.
                    && (!(13..=18).contains(&id) || when == When::Night)
                    && (!(35..=36).contains(&id) || when == When::Break),
                BAD,
            )?;
            let pose = match row.get("pose").map(string).transpose()? {
                None => None,
                Some("sit") => Some(Front),
                Some("loaf") => Some(Loaf),
                Some("stand") => Some(Stand),
                _ => return Err(BAD),
            };
            let mind = match row.get("mind").map(string).transpose()? {
                None => None,
                Some("calm") => Some(CALM),
                Some("play") => Some(PLAYFUL),
                _ => return Err(BAD),
            };
            let min_day = number(required(row, "minDay")?, 1, 366)?;
            check(matches!(min_day, 1 | 91 | 366), BAD)?;
            required(row, "bubble")?;
            let bubble = bubble(row, "bubble", Bubble::Cloud)?;
            let example = row
                .get("example")
                .map(boolean)
                .transpose()?
                .unwrap_or(false);
            if example {
                check(
                    min_day == 1 && when != When::Break && samples.insert(bubble as u32),
                    BAD,
                )?;
            }
            lines.push(Line {
                id,
                topic,
                when,
                pose,
                mind,
                bubble,
                min_day,
                text: copy(row, "text", 511)?,
                invite: row.get("invite").map(|v| self.invitation(v)).transpose()?,
                example,
            });
        }
        lines.sort_by_key(|line| line.id);
        Ok(lines)
    }
}
