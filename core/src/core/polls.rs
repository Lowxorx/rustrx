// SPDX-License-Identifier: GPL-3.0-or-later
//! Polls one starts and ends (MSC3381, the unstable events every client
//! reads and the SDK's timeline shows); voting is `poll_vote` in
//! timeline.rs. (part of `impl Core`)

use super::*;
use matrix_sdk::ruma::events::poll::start::PollKind;
use matrix_sdk::ruma::events::poll::unstable_end::UnstablePollEndEventContent;
use matrix_sdk::ruma::events::poll::unstable_start::{
    NewUnstablePollStartEventContent, UnstablePollAnswer, UnstablePollAnswers, UnstablePollStartContentBlock,
    UnstablePollStartEventContent,
};
use matrix_sdk::ruma::UInt;
use matrix_sdk_ui::timeline::MsgLikeKind;

/// The most answers a poll may have (MSC3381; ruma refuses more).
pub(crate) const POLL_MAX_ANSWERS: usize = 20;

/// A poll's start event: the question and the answers trimmed, empty
/// answers left out, 2 to 20 of them; ids "1".."n" in their order.
/// Multiple choice lets each voter pick up to all of them. Disclosed: the
/// votes show while it is open, else only once it has ended. The text
/// fallback is the question with the numbered answers, for clients
/// without polls.
pub(crate) fn poll_start_content(
    question: &str,
    answers: &[String],
    multiple: bool,
    disclosed: bool,
) -> Result<UnstablePollStartEventContent> {
    let question = question.trim();
    if question.is_empty() {
        bail!("a poll needs a question");
    }
    let texts: Vec<&str> = answers.iter().map(|a| a.trim()).filter(|a| !a.is_empty()).collect();
    if texts.len() < 2 {
        bail!("a poll needs at least two answers");
    }
    if texts.len() > POLL_MAX_ANSWERS {
        bail!("a poll has at most {POLL_MAX_ANSWERS} answers");
    }
    let list: Vec<UnstablePollAnswer> =
        texts.iter().enumerate().map(|(i, t)| UnstablePollAnswer::new((i + 1).to_string(), *t)).collect();
    let mut block = UnstablePollStartContentBlock::new(question, UnstablePollAnswers::try_from(list)?);
    // ruma's default kind is undisclosed and its default one answer: both set here
    block.kind = if disclosed { PollKind::Disclosed } else { PollKind::Undisclosed };
    block.max_selections = UInt::try_from(if multiple { texts.len() } else { 1 })?;
    let mut fallback = question.to_owned();
    for (i, t) in texts.iter().enumerate() {
        fallback.push_str(&format!("\n{}. {t}", i + 1));
    }
    Ok(NewUnstablePollStartEventContent::plain_text(fallback, block).into())
}

/// The end event's text for clients without polls: the answers with the
/// most votes, none when nobody voted.
pub(crate) fn poll_end_text(answers: &[(String, usize)]) -> String {
    let top = answers.iter().map(|(_, n)| *n).max().unwrap_or(0);
    if top == 0 {
        return "The poll has ended. No votes.".to_owned();
    }
    let best: Vec<&str> = answers.iter().filter(|(_, n)| *n == top).map(|(t, _)| t.as_str()).collect();
    if best.len() == 1 {
        format!("The poll has ended. Top answer: {}", best[0])
    } else {
        format!("The poll has ended. Top answers: {}", best.join(", "))
    }
}

impl Core {
    /// A new poll in the room's timeline, through its send queue (a local
    /// echo first, as any message).
    pub(crate) async fn poll_start(
        &self,
        room_id: &str,
        question: &str,
        answers: &[String],
        multiple: bool,
        disclosed: bool,
    ) -> Result<()> {
        let content = poll_start_content(question, answers, multiple, disclosed)?;
        let room = self.room(room_id).await?;
        let tl = self.timeline_for(&room).await?;
        tl.send(content.into()).await?;
        Ok(())
    }

    /// Ends one of our own polls that is still open: no more votes count,
    /// and an undisclosed one shows its votes. Others' polls are refused
    /// here (clients ignore an end from anyone but the poll's sender or a
    /// moderator; Rustrx offers it for one's own only).
    pub(crate) async fn poll_end(&self, room_id: &str, event_id: &str) -> Result<()> {
        let room = self.room(room_id).await?;
        let id = EventId::parse(event_id)?;
        let tl = self.timeline_holding(&room, Some(event_id)).await?;
        let item = tl.item_by_event_id(&id).await.context("the poll is not in the loaded timeline")?;
        if !item.is_own() {
            bail!("only one's own poll can be ended");
        }
        let Some(MsgLikeKind::Poll(poll)) = item.content().as_msglike().map(|m| &m.kind) else {
            bail!("the message is not a poll");
        };
        let r = poll.results();
        if r.end_time.is_some() {
            bail!("the poll has ended already");
        }
        let counts: Vec<(String, usize)> = r
            .answers
            .iter()
            .map(|a| (a.text.clone(), r.votes.get(&a.id).map(Vec::len).unwrap_or(0)))
            .collect();
        room.send(UnstablePollEndEventContent::new(poll_end_text(&counts), id)).await?;
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::Value;

    fn strings(v: &[&str]) -> Vec<String> {
        v.iter().map(|s| s.to_string()).collect()
    }

    fn json_of(c: &UnstablePollStartEventContent) -> Value {
        let UnstablePollStartEventContent::New(new) = c else { panic!("a new poll") };
        serde_json::to_value(new).unwrap()
    }

    /// The event other clients read: kind, max selections, trimmed answers
    /// with unique ids, empty ones left out, and the fallback.
    /// Planted-bug: leave ruma's default kind (undisclosed) in place, or
    /// set max_selections to the answers given rather than those kept.
    #[test]
    fn start_content_is_what_clients_read() {
        let c = poll_start_content("  Lunch?  ", &strings(&[" Pizza ", "", "  ", "Soup", "Salad"]), true, true).unwrap();
        let v = json_of(&c);
        let p = &v["org.matrix.msc3381.poll.start"];
        assert_eq!(p["question"]["org.matrix.msc1767.text"], "Lunch?");
        assert_eq!(p["kind"], "org.matrix.msc3381.poll.disclosed");
        assert_eq!(p["max_selections"], 3);
        let answers = p["answers"].as_array().unwrap();
        let ids: Vec<&str> = answers.iter().map(|a| a["id"].as_str().unwrap()).collect();
        let texts: Vec<&str> = answers.iter().map(|a| a["org.matrix.msc1767.text"].as_str().unwrap()).collect();
        assert_eq!(ids, ["1", "2", "3"]);
        assert_eq!(texts, ["Pizza", "Soup", "Salad"]);
        assert_eq!(v["org.matrix.msc1767.text"], "Lunch?\n1. Pizza\n2. Soup\n3. Salad");

        let single = json_of(&poll_start_content("Q", &strings(&["a", "b"]), false, false).unwrap());
        let p = &single["org.matrix.msc3381.poll.start"];
        assert_eq!(p["kind"], "org.matrix.msc3381.poll.undisclosed");
        assert_eq!(p["max_selections"], 1);
    }

    /// Planted-bug: count the answers before the empty ones are left out,
    /// or allow 21.
    #[test]
    fn start_content_refuses_what_is_not_a_poll() {
        assert!(poll_start_content(" ", &strings(&["a", "b"]), false, true).is_err());
        assert!(poll_start_content("Q", &strings(&["a", " ", ""]), false, true).is_err());
        let many: Vec<String> = (0..21).map(|i| i.to_string()).collect();
        assert!(poll_start_content("Q", &many, false, true).is_err());
        assert!(poll_start_content("Q", &many[..20], false, true).is_ok());
    }

    /// Planted-bug: name the first answer when two share the top.
    #[test]
    fn end_text_names_the_top_answers() {
        let a = |v: &[(&str, usize)]| v.iter().map(|(t, n)| (t.to_string(), *n)).collect::<Vec<_>>();
        assert_eq!(poll_end_text(&a(&[("x", 0), ("y", 0)])), "The poll has ended. No votes.");
        assert_eq!(poll_end_text(&a(&[("x", 1), ("y", 3)])), "The poll has ended. Top answer: y");
        assert_eq!(poll_end_text(&a(&[("x", 2), ("y", 2), ("z", 1)])), "The poll has ended. Top answers: x, y");
    }
}
