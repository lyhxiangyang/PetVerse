use super::*;

impl Session {
    pub(super) fn proactive_event(&mut self, i: Input) -> Result<(), i32> {
        let pressed = self.pending_touch();
        let talk = &mut self.proactive;
        let p = self.pet.as_mut().ok_or(REJECTED)?;
        if self.store.is_preview() || self.host.exited() || !talk.available {
            return Err(REJECTED);
        }
        if i.op == ENV {
            // A change of environment can flush outstanding revocations.
            // Duplicate ENV immediately after sync cannot spin on a lock.
            let changed = talk.blocked == i.ready();
            talk.retry(&mut self.store, p.now, changed);
            talk.blocked = !i.ready();
            if talk.blocked {
                talk.cancel(p);
                talk.active = None;
            }
            return Ok(());
        }
        if i.op == POLL {
            if talk.round.is_some() {
                return Err(REJECTED);
            }
            if talk.deferred.is_some()
                || talk.delay(p, self.host.save_pending || pressed) != Some(0)
            {
                return Ok(());
            }
            talk.poll_at = p.now + MINUTE;
            if !i.ready() {
                talk.active = None;
                return Ok(());
            }
            let c = talk.clock.filter(|c| c.at == p.now).ok_or(REJECTED)?;
            let Some((followup, rest)) = talk.source(p.now, i.idle, None) else {
                return Ok(());
            };
            if !talk.due(p, c) {
                return Ok(());
            }
            let Some(pose) = p.speech_pose() else {
                return Ok(());
            };
            let Some(index) = talk.choose(p, c, pose, rest) else {
                return Ok(());
            };
            talk.round = Some(Round {
                phase: PREPARED,
                token: crate::api::next_token().ok_or(INTERNAL)?,
                index,
                support: p.support(),
                epoch: self.epoch,
                input_stamp: p.input_stamp,
                pose_since: p.since,
                followup,
                rest,
                anchor: p.now,
                remaining: TICKET_MS,
                hold: 0,
            });
            p.prepare_speech();
            return Ok(());
        }
        // Validate the exact ticket and transition before any side effects.
        let mut r = talk.round.filter(|r| r.token == i.token).ok_or(REJECTED)?;
        if i.op == CANCEL {
            talk.cancel(p);
            return Ok(());
        }
        let line = &talk.lines[r.index];
        let answer = line.invite.as_ref().map(|i| i.event);
        match i.op {
            VERIFY if r.phase == PREPARED => (),
            SHOWN if r.phase == VERIFIED => (),
            READ | EXPIRE if r.phase >= SHOWING => (),
            YES | LATER if r.phase == SHOWING && answer.is_some() => (),
            _ => return Err(REJECTED),
        }
        let Some(c) = talk.clock.filter(|c| c.at == p.now) else {
            talk.cancel(p);
            return Err(REJECTED);
        };
        if !i.ready()
            || !r.valid(p, self.epoch)
            || !line.supported(&p.pack)
            || !talk.enabled()
            || talk.blocked
            || talk.deferred.is_some()
            || self.host.save_pending
            || !c.matches(line.when)
            || (i.op != VERIFY && i.flags & VISIBLE == 0)
            || (r.phase >= SHOWING && i.flags & CONTINUOUS == 0)
        {
            talk.cancel(p);
            return Ok(());
        }
        if r.phase < SHOWING {
            let valid_source = if i.op == VERIFY {
                talk.source(p.now, i.idle, Some(r))
            } else {
                // The last sample was taken immediately before the first
                // paint. Never poll input from a presentation callback.
                Some((r.followup, r.rest))
            };
            let line = &talk.lines[r.index];
            if !talk.due(p, c)
                || !valid_source.is_some_and(|(followup, rest)| {
                    followup == r.followup
                        && (!followup || talk.recent.is_some_and(|t| p.now - t <= 10 * MINUTE))
                        && p.speech_pose()
                            .is_some_and(|pose| talk.eligible(p, c, line, pose, rest))
                })
            {
                talk.cancel(p);
                return Ok(());
            }
            if i.op == VERIFY {
                if let Err(e) = self.store.check_proactive(talk.record.revision) {
                    talk.cancel(p);
                    return Err(talk.failure(e));
                }
                r.phase = VERIFIED;
            } else {
                // The first visible paint already happened. A busy writer
                // must not turn it into a new opportunity after unlock.
                let next = &mut talk.record;
                next.last_shown_ms = c.unix;
                next.line_ms[line.id as usize - 1] = c.unix;
                next.topic_ms[line.topic as usize] = c.unix;
                if line.when == When::Night {
                    next.last_night_day = Some(c.day())
                }
                talk.live_shown = Some(p.now);
                talk.active = None;
                if let Err(code) = talk.save(&mut self.store, p.now) {
                    talk.reset(p);
                    return Err(code);
                }
                p.begin_speech();
                r.phase = SHOWING;
                r.remaining = if answer.is_some() { ASK_MS } else { SAY_MS };
                r.anchor = p.now;
                r.hold = i.hold;
            }
            talk.round = Some(r);
            return Ok(());
        }

        let left = r.left(p.now);
        if matches!(i.op, YES | LATER) && r.hold == 0 && p.now - r.anchor > r.remaining {
            // At the deadline a real press wins. A later unsolicited
            // click cannot revive an expired surface or infer a miss.
            talk.cancel(p);
            return Err(REJECTED);
        }
        match i.op {
            YES | LATER => {
                let event = answer.ok_or(REJECTED)?;
                // Clear backoff exactly once, independent of the pat reward.
                if let Err(e) = talk.missed(&mut self.store, p.now, 0) {
                    talk.cancel(p);
                    return Err(e);
                }
                talk.interact(p);
                if i.op == LATER {
                    talk.cancel(p);
                    return Ok(());
                }
                r.token = crate::api::next_token().ok_or(INTERNAL)?;
                r.phase = ANSWERED;
                r.anchor = p.now;
                r.remaining = SAY_MS;
                r.hold = i.hold;
                p.answer(event);
                r.input_stamp = p.input_stamp;
            }
            EXPIRE if left == 0 && r.hold == 0 && i.hold == 0 => {
                talk.cancel(p);
                if r.phase == SHOWING && answer.is_some() {
                    talk.missed(&mut self.store, p.now, (talk.record.missed + 1).min(2))?;
                }
                return Ok(());
            }
            _ => {
                // Account the old union before applying the new one. Focus
                // or a press at the exact deadline wins over an expiry.
                r.remaining = left.max(1);
                r.anchor = p.now;
                r.hold = i.hold;
            }
        }
        talk.round = Some(r);
        Ok(())
    }
}
