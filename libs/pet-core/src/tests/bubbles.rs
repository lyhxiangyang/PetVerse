//! Feed real pack bytes and reply calls through the C boundary. Only the
//! synthetic grids and in-memory profiles are used here.
use super::{GRID_A, GRID_B};
use crate::{
    Handle, PvFrameEx, api,
    pack::{Pack, PvPackInfo},
    pv_adopt, pv_close, pv_event, pv_rename, pv_reply, pv_reply_ex, with_session,
};
use serde_json::{Value, json};
use std::{ffi::CString, ptr};

fn rejects(bytes: &[u8], status: i32) {
    let mut pack = ptr::null_mut();
    let mut info = PvPackInfo {
        schema: 7,
        ..Default::default()
    };
    let mut error = [0u8; 256];
    let code = unsafe {
        api::pv_pack_create(
            bytes.as_ptr(),
            bytes.len() as u32,
            &mut pack,
            &mut info,
            error.as_mut_ptr().cast(),
            error.len() as u32,
        )
    };
    assert_eq!(code, status);
    assert!(pack.is_null());
    assert_eq!(info, PvPackInfo::default());
    assert_ne!(error[0], 0);
}

#[test]
fn style_fields_are_closed_enums_and_reject_duplicate_or_misplaced_keys() {
    let base: Value = serde_json::from_slice(GRID_A).unwrap();
    for value in [
        json!(""),
        json!("Cloud"),
        json!("cloud "),
        json!("cluod"),
        json!("cloud\u{0}"),
        json!("../cloud.svg"),
        json!("PingFang SC"),
        json!("run()"),
        json!(true),
        json!(1),
        json!(["mist"]),
        json!({"name":"mist"}),
        json!(null),
    ] {
        let status = if value.is_null() { -2 } else { -6 };
        let mut welcome = base.clone();
        welcome["welcomeBubble"] = value.clone();
        rejects(&serde_json::to_vec(&welcome).unwrap(), status);
        let mut line = base.clone();
        line["replies"]["greet"][0]["bubble"] = value;
        rejects(&serde_json::to_vec(&line).unwrap(), status);
    }
    let mut invalid = base.clone();
    invalid["bubble"] = json!("night");
    rejects(&serde_json::to_vec(&invalid).unwrap(), -6);
    for key in ["welcomeBubble", "font", "script"] {
        let mut invalid = base.clone();
        invalid["replies"]["greet"][0][key] = json!("note");
        rejects(&serde_json::to_vec(&invalid).unwrap(), -6);
    }
    let valid = serde_json::to_string(&base).unwrap();
    for (key, replacement) in [
        (
            r#""welcome":"#,
            r#""welcomeBubble":"note","welcomeBu\u0062ble":"mist","welcome":"#,
        ),
        (r#""text":"#, r#""bubble":"cloud","bubble":"cloud","text":"#),
        (
            r#""text":"#,
            r#""bubble":"ears","bu\u0062ble":"night","text":"#,
        ),
    ] {
        let bytes = valid.replacen(key, replacement, 1);
        assert_ne!(bytes, valid);
        rejects(bytes.as_bytes(), -2);
    }
}

#[test]
fn welcome_and_each_category_have_independent_defaults() {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    v.as_object_mut().unwrap().remove("welcome");
    v.as_object_mut().unwrap().remove("replies");
    let pack = Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap();
    assert_eq!(pack.welcome_bubble as u32, 1);
    assert_eq!(pack.replies.map(|lines| lines[0].bubble as u32), [1, 2, 5]);
    let styles = ["cloud", "ears", "night", "note", "burst", "mist"];
    for (i, style) in styles.into_iter().enumerate() {
        v["welcomeBubble"] = json!(style);
        for category in ["greet", "affection", "joke"] {
            v["replies"][category] = json!([{"text":"same","bubble":style},{"text":"same"}]);
        }
        let pack = Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap();
        assert_eq!(pack.welcome_bubble as usize, i + 1);
        for (lines, default) in pack.replies.iter().zip([1, 2, 5]) {
            assert_eq!(lines[0].bubble as usize, i + 1);
            assert_eq!(lines[1].bubble as u32, default);
        }
    }
}

struct Chat(Handle);

impl Chat {
    fn open(v: &Value, nickname: &str, welcome: u32) -> Self {
        let bytes = serde_json::to_vec(v).unwrap();
        let mut pack = ptr::null_mut();
        let mut info = PvPackInfo::default();
        let name = CString::new(nickname).unwrap();
        unsafe {
            assert_eq!(
                api::pv_pack_create(
                    bytes.as_ptr(),
                    bytes.len() as u32,
                    &mut pack,
                    &mut info,
                    ptr::null_mut(),
                    0,
                ),
                0
            );
            assert_eq!(api::pv_pack_welcome_bubble(pack), welcome);
            let ctx = api::pv_open_pack(c":memory:".as_ptr(), pack);
            assert_eq!(api::pv_pack_welcome_bubble(pack), welcome);
            api::pv_pack_close(pack);
            assert!(!ctx.is_null());
            assert_eq!(pv_adopt(ctx, name.as_ptr()), 0);
            crate::pv_bounds(ctx, 0., 0., 1000., 720.);
            pv_event(ctx, 13);
            pv_event(ctx, 11);
            Self(ctx)
        }
    }

    fn step(&self, ms: u32) -> PvFrameEx {
        with_session(self.0, None, |s| Some(s.step(ms))).unwrap()
    }

    fn next(&self, category: u32) -> (String, u32, u32) {
        let mut buf = [0xffu8; 512];
        let mut bubble = 0;
        let n = unsafe { pv_reply_ex(self.0, category, buf.as_mut_ptr().cast(), 512, &mut bubble) }
            as usize;
        assert!(n > 0 && n < 512);
        assert_eq!(buf[n], 0);
        let text = std::str::from_utf8(&buf[..n]).unwrap().to_owned();
        (text, bubble, self.step(0).physical)
    }
}

impl Drop for Chat {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) };
    }
}

#[test]
fn identical_words_follow_reordered_clips_events_and_gestures_across_sessions() {
    let mut v: Value = serde_json::from_slice(GRID_B).unwrap();
    v["welcomeBubble"] = json!("note");
    v["replies"]["greet"] = json!([
        {"text":"同一句","bubble":"night","event":"custom.flash"},
        {"text":"同一句","bubble":"mist","clip":"blink"},
        {"text":"同一句","bubble":"ears","gesture":"touch.pat"},
        {"text":"同一句"},
    ]);
    v["replies"]["affection"] = json!([{"text":"同一句","bubble":"burst","clip":"blink"}]);
    let original = Chat::open(&v, "测试", 4);
    v["welcomeBubble"] = json!("mist");
    v["replies"]["greet"].as_array_mut().unwrap().rotate_left(1);
    let rotated = Chat::open(&v, "测试", 6);
    let expected = [(3, 6), (6, 4), (2, 3), (1, 0)];
    for i in 0..8 {
        for (chat, j) in [(&original, i % 4), (&rotated, (i + 1) % 4)] {
            let (style, tile) = expected[j];
            assert_eq!(chat.next(0), ("同一句".into(), style, tile));
            assert_eq!(chat.next(1), ("同一句".into(), 5, 4));
            assert_eq!(chat.step(400).physical, 0);
        }
    }
}

#[test]
fn maximum_expanded_utf8_line_requires_space_for_nul_and_retries_the_same_action() {
    let mut v: Value = serde_json::from_slice(GRID_B).unwrap();
    let prefix = "字".repeat(138) + "!";
    let name = "🐾".repeat(24);
    v["replies"]["greet"] = json!([
        {"text":format!("{prefix}{{name}}"),"bubble":"mist","gesture":"touch.pat"},
        {"text":"下句","bubble":"ears","clip":"blink"},
    ]);
    let chat = Chat::open(&v, &name, 1);
    let mut bytes = [0xa5u8; 513];
    let mut style = 99;
    let buf = bytes.as_mut_ptr().cast();
    let idle = chat.step(0);
    unsafe {
        assert_eq!(pv_reply_ex(chat.0, 0, buf, 511, &mut style), 0);
        assert_eq!((style, bytes[0], bytes[511]), (99, 0, 0xa5));
        assert_eq!(chat.step(0), idle);
        assert_eq!(pv_reply_ex(chat.0, 0, buf, 512, &mut style), 511);
        assert_eq!(&bytes[..511], format!("{prefix}{name}").as_bytes());
        assert_eq!((style, bytes[511], bytes[512]), (6, 0, 0xa5));
        let pat = chat.step(137);
        assert_ne!(pat.flags & crate::flags::PAT, 0);
        assert_eq!(pv_reply_ex(chat.0, 0, buf, 512, ptr::null_mut()), 0);
        assert_eq!(pv_reply_ex(chat.0, 0, buf, 6, &mut style), 0);
        assert_eq!(pv_reply(chat.0, 0, buf, 6), 0);
        assert_eq!(style, 6);
        assert_eq!(chat.step(0), pat);
        assert_eq!(pv_reply(chat.0, 0, buf, 7), 6);
        assert_eq!(&bytes[..6], "下句".as_bytes());
        assert_eq!(chat.step(0).physical, 4);
        assert_eq!(pv_rename(chat.0, c"新".as_ptr()), 0);
    }
    assert_eq!(chat.next(0), (prefix + "新", 6, 3));
}
