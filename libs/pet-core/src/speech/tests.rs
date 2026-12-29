use super::*;
use serde_json::{Value, json};
use std::collections::BTreeSet;

fn book() -> Value {
    serde_json::from_str(SOURCE).unwrap()
}

fn rejects(mutator: impl FnOnce(&mut Value)) {
    let mut value = book();
    mutator(&mut value);
    assert!(catalog::read(&value.to_string()).is_none());
}

#[test]
fn reject_ambiguous_keys_unsafe_invites_and_consent_mismatches() {
    for (key, value) in [
        ("id", json!("B1")),
        ("id", json!("B65")),
        ("id", json!("B00")),
        ("id", json!("B01")),
        ("minDay", json!(90)),
        ("topic", json!("night")),
        ("when", json!("night")),
        ("topic", json!("break")),
        ("when", json!("break")),
        ("pose", json!("walk")),
        ("mind", json!("rest")),
        ("text", json!(" {name}")),
        ("text", json!("{name}")),
        ("text", json!("a".repeat(512))),
        ("example", json!(1)),
        ("example", json!(true)),
        ("other", json!(true)),
        ("invite", Value::Null),
        ("invite", json!({})),
    ] {
        rejects(|v| v["proactive"]["lines"][6][key] = value);
    }
    for (key, value) in [
        ("clip", "idle.front"),
        ("event", "invite.offer"),
        ("event", "invite.hit"),
        ("event", "air.fall"),
        ("event", "touch.pat"),
        ("event", "chat.greet"),
        ("event", "answer.unknown"),
        ("event", "idle.stretch"),
        ("accept", "待会儿"),
        ("reply", ""),
        ("accept", &"好".repeat(22)),
        ("reply", "换\n行"),
    ] {
        rejects(|v| v["proactive"]["lines"][6]["invite"][key] = json!(value));
    }
    rejects(|v| v["proactive"]["lines"] = json!([]));
    rejects(|v| v["proactive"]["lines"][2]["minDay"] = json!(91));
    rejects(|v| v["proactive"]["lines"][12]["example"] = json!(true));
    rejects(|v| v["proactive"]["lines"][35]["example"] = json!(true));
    rejects(|v| v["proactive"]["lines"][1]["example"] = json!(true));
    rejects(|v| v["proactive"]["lines"][2]["pose"] = json!("rest"));
    rejects(|v| v["proactive"]["lines"][2]["bubble"] = json!("other"));
    rejects(|v| v["replies"]["greet"][0]["text"] = json!("{name}"));
    rejects(|v| v["welcome"] = json!("?\u{0}"));
}

#[test]
fn reordering_does_not_reassign_slots_or_change_permission_semantics() {
    let mut source = book();
    let rows = source["proactive"]["lines"].as_array_mut().unwrap();
    for i in 37..=64 {
        let mut row = rows[3].clone();
        row["id"] = json!(format!("B{i:02}"));
        rows.push(row);
    }
    rows[12]["id"] = json!("B35");
    rows[34]["id"] = json!("B13");
    rows.reverse();
    let reordered = catalog::read(&source.to_string()).unwrap();
    assert_eq!(reordered.lines.len(), 64);
    for (index, l) in reordered.lines.iter().enumerate() {
        assert_eq!(l.id as usize, index + 1);
    }
    assert_eq!(reordered.lines[12].when, When::Break);
    assert_eq!(reordered.lines[34].when, When::Night);
    assert_eq!(reordered.lines[0].when, When::Evening);
    assert_eq!(reordered.lines[0].bubble, Bubble::Night);
}

#[test]
fn every_visible_string_is_plain_short_and_independent_of_species_and_names() {
    fn check(text: &str, limit: usize) {
        assert!(!text.is_empty() && text.chars().count() <= limit, "{text}");
        assert!(!text.contains(['{', '}', '\n', '\r', '\0']));
        for word in [
            "龙猫", "星月", "晴芽", "耳", "爪", "尾巴", "胡须", "翅", "绒毛", "鼻", "肚", "眼睛",
            "下巴", "脸",
        ] {
            assert!(!text.contains(word), "{text}");
        }
    }
    let mut texts = BTreeSet::new();
    check(&BOOK.welcome, 18);
    for choice in BOOK.choices.iter().chain(&BOOK.labels) {
        check(choice, 6);
    }
    for group in &BOOK.replies {
        for item in group {
            check(&item.text, 18);
            assert!(texts.insert(&item.text));
        }
    }
    for l in lines() {
        check(&l.text, 17);
        assert!(texts.insert(&l.text));
        if let Some(i) = &l.invite {
            check(&i.accept, 3);
            check(&i.later, 3);
            check(&i.reply, 13);
            assert!(texts.insert(&i.reply));
        }
    }
    assert_eq!(texts.len(), 12 + 36 + 16);
    for help in [&BOOK.help, &BOOK.compact] {
        for (_, step) in &help.steps {
            check(step, 80);
        }
        check(&help.settings, 150);
        check(&help.preview, 48);
    }
}
