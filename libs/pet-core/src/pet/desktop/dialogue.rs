//! Local, user-initiated continuations. Autonomous SAY and ASK still go
//! through the complete proactive selection, verification and receipt path.
use super::*;
use crate::{
    api::{INTERNAL, next_token},
    speech::Topic,
    store::Store,
};
use Event::*;

#[derive(Clone, Copy)]
pub(super) struct Card {
    question: &'static str,
    style: u32,
    answers: [(&'static str, &'static str, Event); 2],
}
#[derive(Clone, Copy)]
pub(super) struct Dialogue {
    token: u64,
    card: Card,
    choice: Option<usize>,
}
impl Dialogue {
    pub fn describe(self, s: &mut State) {
        s.token = self.token;
        if self.choice.is_none() {
            s.flags |= CHOICES;
        }
        s.bubble = if self.choice.is_some() {
            self.card.style % 6 + 1
        } else {
            self.card.style
        };
    }
    pub fn text(self, token: u64, field: u32) -> Option<&'static str> {
        if self.token != token {
            return None;
        }
        match (field, self.choice) {
            (LINE, None) => Some(self.card.question),
            (LINE, Some(n)) => Some(self.card.answers[n].1),
            (LABEL_A | LABEL_B, None) => Some(self.card.answers[(field - LABEL_A) as usize].0),
            _ => None,
        }
    }
}

impl Pet {
    pub(super) fn personal_card(&self) -> bool {
        let d = &self.desktop;
        let scene = d
            .current
            .filter(|_| d.dialogue.is_some())
            .map(|b| b.scene)
            .or_else(|| d.context.map(|(s, _)| s));
        d.record.options & SHARE != 0
            && d.record.preference() != 0
            && matches!(scene, Some(NEAR | BOND))
    }

    pub(crate) fn desktop_topic(&self) -> Option<Topic> {
        let (id, until) = self.desktop.context?;
        if until <= self.now {
            return None;
        }
        Some(match id {
            NEAR | WRITING | NAP => Topic::Quiet,
            STROKE | REPEAT => Topic::Affection,
            MISHAP | GAME => Topic::Surprise,
            STUDY => Topic::Secret,
            _ => Topic::Daily,
        })
    }

    pub(super) fn card(&self) -> Option<(u32, Card)> {
        let (scene, until) = self.desktop.context?;
        if self.now >= until
            || !self.desktop.safe(self)
            || !self.available_for_desktop()
            || (self.desktop.exact && !self.desktop.quiet.paused)
            || self.desktop.dialogue.is_some()
        {
            return None;
        }
        let (question, style, a, b) = match scene {
            WRITING if self.desktop.quiet.moved => (
                "我刚才走得够轻吧？",
                1,
                ("像朵云", "那我再轻一点，连云也听不见。", AnswerCozy),
                ("还是听见啦", "嘘，我把脚步藏好了。", AnswerRest),
            ),
            WRITING => (
                "我在这里安静地陪你，好吗？",
                1,
                ("好呀", "那我就靠在这儿歇一会儿。", AnswerRest),
                ("抬头看看", "抬起头啦，刚好看见你。", AnswerLook),
            ),
            BOND => (
                "今天是个纪念日。一起庆祝一下吗？",
                3,
                ("一起庆祝", "把今天折成一颗星，放在这里。", AnswerSpark),
                ("安静坐坐", "好，这样就很好。", AnswerRest),
            ),
            NEAR if self.desktop.record.options & SHARE != 0
                && self.desktop.record.preference() == CALM =>
            {
                (
                    "记得你喜欢静静坐一会儿。今天也这样吗？",
                    6,
                    ("一起坐坐", "嗯，我把脚步放轻。", AnswerRest),
                    ("换个花样", "那我给你转个小圈。", AnswerRoll),
                )
            }
            NEAR if self.desktop.record.options & SHARE != 0
                && self.desktop.record.preference() == PLAY =>
            {
                (
                    "记得你喜欢一起玩。要看我跳一下吗？",
                    5,
                    ("跳一下", "看，轻轻落地！", AnswerHop),
                    ("先歇会儿", "听你的，安静一会儿。", AnswerRest),
                )
            }
            NEAR if self.routine.traits.curiosity >= 55 => (
                "刚才听见一滴雨。想听它落在哪儿吗？",
                4,
                ("听一听", "嗒，落在了我的鼻尖上！", AnswerSurprise),
                ("先收好", "好，藏进小小的云里。", AnswerCozy),
            ),
            NEAR => (
                "我在旁边坐得很安静吧？",
                1,
                ("像朵云", "那就让这朵云再停一会儿。", AnswerRest),
                ("偷看见啦", "咦，原来你也在偷偷看我。", AnswerLook),
            ),
            TRIP => (
                match self.desktop.trip.last {
                    1 => "我带回一颗小星星，想看它闪一下吗？",
                    2 => "路上捡到一片叶子，听听它的声音吗？",
                    _ => "我带回一封折好的信，要拆开吗？",
                },
                4,
                ("看看吧", "拿好，连路上的风也藏在里面了。", AnswerSpark),
                ("收起来", "好，放进我们的小收藏。", AnswerTidy),
            ),
            TIDY => (
                "刚才理了半天，哪里还翘着？",
                2,
                ("头顶", "好，我再捋一捋。", AnswerTidy),
                ("整齐啦", "那我可以放心伸个懒腰啦。", AnswerStretch),
            ),
            STUDY => (
                "刚学会把风折进一封信。要拆开吗？",
                4,
                ("拆开看看", "呼，第一行就飞走啦！", AnswerBreeze),
                ("先压好", "嗯，让它在纸里睡一会儿。", AnswerRest),
            ),
            GAME => (
                "刚才那一招，看清了吗？",
                5,
                ("再来一次", "这回慢一点。看，转了个圈！", AnswerRoll),
                ("歇一会儿", "好，刚好坐下来喘口气。", AnswerRest),
            ),
            NAP => (
                "刚才梦里有张小床。猜猜它在哪儿？",
                3,
                ("月亮上", "猜对了，弯弯的，正好躺下。", AnswerRest),
                ("云朵里", "难怪醒来还觉得软绵绵的。", AnswerCozy),
            ),
            MISHAP => (
                "刚才那一下，你看见啦？",
                5,
                ("看见啦", "我本来想悄悄站稳的。", AnswerSurprise),
                ("没看见", "那我就若无其事地伸个腰。", AnswerStretch),
            ),
            STROKE | REPEAT => (
                "刚才那一下，暖乎乎的。还要靠近一点吗？",
                2,
                ("靠一靠", "这儿刚好。", AnswerCozy),
                ("歇一会儿", "好，眯一小会儿。", AnswerRest),
            ),
            CORNER | SPACE => (
                "刚才发现一个小角落。给它起个名吧？",
                6,
                ("午睡湾", "好名字，我先试试这里软不软。", AnswerRest),
                ("望风台", "收到！让我探探风向。", AnswerLook),
            ),
            _ => (
                "刚才那阵风，你也感觉到了吗？",
                6,
                ("有一点", "我还在这儿，站稳啦。", AnswerBreeze),
                ("很安静呀", "看来是我自己晃了一下。", AnswerSurprise),
            ),
        };
        (self.has_motion(ChatOpen) && self.has_motion(a.2) && self.has_motion(b.2)).then_some((
            scene,
            Card {
                question,
                style,
                answers: [a, b],
            },
        ))
    }

    fn check_display_grant(&mut self, store: &Store) -> Result<(), i32> {
        if self.personal_card() && store.check_desktop(self.desktop.record).is_err() {
            self.reset_desktop();
            return Err(STORAGE);
        }
        Ok(())
    }

    pub(super) fn converse(&mut self, store: &Store, op: u32, token: u64) -> Result<(), i32> {
        if op == TALK {
            let (scene, card) = self.card().ok_or(REJECTED)?;
            self.check_display_grant(store)?;
            let token = next_token().ok_or(INTERNAL)?;
            self.finish_desktop();
            self.desktop.context = None;
            self.desktop.dialogue = Some(Dialogue {
                token,
                card,
                choice: None,
            });
            self.present_beat(scene, QUESTION, 1, ChatOpen, 12_000);
            return Ok(());
        }
        let turn = self
            .desktop
            .dialogue
            .filter(|d| d.token == token)
            .ok_or(REJECTED)?;
        if op == DISMISS {
            self.finish_desktop();
            return Ok(());
        }
        if turn.choice.is_some() || !self.desktop.safe(self) {
            return Err(REJECTED);
        }
        self.check_display_grant(store)?;
        let n = usize::from(op == SECOND);
        let scene = self.desktop.current.ok_or(REJECTED)?.scene;
        self.desktop.dialogue = Some(Dialogue {
            token: next_token().ok_or(INTERNAL)?,
            choice: Some(n),
            ..turn
        });
        self.present_beat(scene, REPLY, 2, turn.card.answers[n].2, 4000);
        Ok(())
    }
}
