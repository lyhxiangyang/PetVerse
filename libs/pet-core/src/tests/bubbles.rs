//! Real C calls on isolated in-memory sessions. All speech comes from core;
//! changing a pack may change an optional reply action, never its copy.
use super::{GRID_A, GRID_B, command, epoch, open_local, preview, step};
use crate::{
    Event, Handle, api, life::pv_life_sync, pack::PvPackInfo, pv_adopt, pv_bounds, pv_close,
    pv_rename, pv_reply_ex, speech::pv_speech_text,
};
use serde_json::{Value, json};
use std::ptr;

fn rejects(bytes: &[u8]) {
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
    assert!(code < 0);
    assert!(pack.is_null());
    assert_eq!(info, PvPackInfo::default());
    assert_ne!(error[0], 0);
}

#[test]
fn old_and_nested_speech_fields_are_not_a_pack_extension_point() {
    let base: Value = serde_json::from_slice(GRID_A).unwrap();
    for key in [
        "welcome",
        "welcomeBubble",
        "help",
        "compact",
        "patLabel",
        "acceptLabel",
        "offerHint",
        "inviteLabel",
        "choices",
        "replies",
        "proactive",
        "speech",
        "bubble",
        "script",
        "font",
        "topic",
        "example",
        "lineId",
    ] {
        for v in [
            json!("cloud"),
            json!({"text":"替换"}),
            json!(true),
            Value::Null,
        ] {
            let mut data = base.clone();
            data[key] = v.clone();
            rejects(&serde_json::to_vec(&data).unwrap());
            let mut data = base.clone();
            data["actions"][0][key] = v;
            rejects(&serde_json::to_vec(&data).unwrap());
        }
    }
    let mut data = base.clone();
    data["manual"][0]["label"] = json!("替换");
    rejects(&serde_json::to_vec(&data).unwrap());
    data = base.clone();
    data["events"]["chat.greet"] = json!({"reaction":"r","text":"替换"});
    data["reactions"] = json!({"r":{"clip":"blink"}});
    rejects(&serde_json::to_vec(&data).unwrap());
    let duplicate = serde_json::to_string(&base).unwrap().replacen(
        '{',
        r#"{"welcome":"甲","welco\u006de":"乙","#,
        1,
    );
    rejects(duplicate.as_bytes());
}

struct Chat(Handle);
impl Drop for Chat {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) };
    }
}
impl Chat {
    fn open(bytes: &[u8]) -> Self {
        let ctx = preview(bytes);
        unsafe {
            assert_eq!(pv_life_sync(ctx, 1_704_099_600_000, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"暗号甲".as_ptr()), 0);
            pv_bounds(ctx, 0., 0., 1000., 720.);
        }
        assert_eq!(command(ctx, 13), 0);
        assert_eq!(command(ctx, 11), 0);
        Self(ctx)
    }

    fn text(&self, field: u32, index: u32) -> (String, u32) {
        let mut buf = [0xffu8; 2048];
        let mut bubble = 99;
        let n = unsafe {
            pv_speech_text(
                self.0,
                field,
                index,
                buf.as_mut_ptr().cast(),
                2048,
                &mut bubble,
            )
        } as usize;
        assert!(n > 0 && n < buf.len());
        assert_eq!(buf[n], 0);
        (String::from_utf8(buf[..n].to_vec()).unwrap(), bubble)
    }

    fn next(&self, category: u32) -> (String, u32) {
        let mut buf = [0xffu8; 512];
        let mut bubble = 0;
        let n = unsafe {
            pv_reply_ex(
                self.0,
                epoch(self.0),
                category,
                buf.as_mut_ptr().cast(),
                512,
                &mut bubble,
            )
        } as usize;
        assert!(n > 0 && n < buf.len());
        assert_eq!(buf[n], 0);
        (String::from_utf8(buf[..n].to_vec()).unwrap(), bubble)
    }
}

fn base_only() -> Vec<u8> {
    let mut grid: Value = serde_json::from_slice(GRID_A).unwrap();
    grid["actions"] = json!([{"id":"base","frames":[0],"fps":1,"loop":true}]);
    grid["events"] = json!({"pose.base":"base"});
    grid.as_object_mut().unwrap().remove("zones");
    grid.as_object_mut().unwrap().remove("manual");
    serde_json::to_vec(&grid).unwrap()
}

#[test]
fn guides_include_only_supported_controls_and_do_not_consume_replies() {
    let local = Chat(open_local());
    let help = local.text(2, 0);
    assert_eq!(help.1, 0);
    for s in [
        "双击",
        "拖动",
        "滑翔",
        "等它举起手，再单击回应。",
        "主动交流",
        "默认关闭",
        "看看示例",
        "互动后",
        "距上次输入",
        "不记录、不上传",
        "系统专注",
        "保持静音",
    ] {
        assert!(help.0.contains(s), "{s}");
    }
    let compact = local.text(8, 0);
    for guide in [&help.0, &compact.0] {
        assert!(guide.contains("等它举起手，再单击回应。"));
        assert!(!guide.contains("表演"));
    }
    assert!(compact.0.len() < help.0.len());
    assert_eq!(compact.1, 0);
    let minimal = Chat::open(&base_only());
    for field in [2, 8] {
        let guide = minimal.text(field, 0).0;
        for s in ["双击", "拖动", "预览"] {
            assert!(guide.contains(s), "{guide}");
        }
        for s in [
            "摸一摸",
            "位置",
            "滑翔",
            "侧边",
            "顶边",
            "击掌",
            "举起手",
            "表演",
            "设置",
        ] {
            assert!(!guide.contains(s), "{guide}");
        }
    }
    assert_eq!(local.text(1, 0), minimal.text(1, 0));
    assert_eq!(local.text(1, 0).1, 1);
    for field in 3..=7 {
        let copy = local.text(field, 0);
        assert_eq!(copy.1, 0);
        assert_eq!(copy, minimal.text(field, 0));
    }
    for (i, label) in ["打招呼", "撒个娇", "讲笑话"].iter().enumerate() {
        assert_eq!(local.text(7, i as u32), ((*label).to_owned(), 0));
    }
    let idle = step(minimal.0, 0);
    assert_eq!(minimal.next(0).1, 1);
    assert_eq!(step(minimal.0, 0), idle);
}

#[test]
fn preview_guidance_distinguishes_author_clips_from_the_framework_high_five() {
    for (invite, manual) in [(false, false), (false, true), (true, false), (true, true)] {
        let mut v: Value = serde_json::from_slice(&base_only()).unwrap();
        if invite {
            v["actions"].as_array_mut().unwrap().extend([
                json!({"id":"offer","frames":[1,5,1],"ms":[250,1100,250],"acceptWindowMs":[250,1350]}),
                json!({"id":"hit","frames":[2],"ms":[500]}),
            ]);
            v["events"]["invite.offer"] = json!("offer");
            v["events"]["invite.hit"] = json!("hit");
        }
        if manual {
            v["actions"]
                .as_array_mut()
                .unwrap()
                .push(json!({"id":"w","frames":[3,4],"ms":[120,180]}));
            v["manual"] = json!([{"name":"挥手","clip":"w"}]);
        }
        let bytes = serde_json::to_vec(&v).unwrap();
        let chat = Chat::open(&bytes);
        let h = chat.0;
        assert_eq!(command(h, 12), 0);
        let before = step(h, 0);
        for field in [2, 8] {
            let guide = chat.text(field, 0).0;
            assert_eq!(guide.contains("等它举起手，再单击回应。"), invite);
            assert_eq!(guide.contains("可在键盘操作中查看包内表演。"), manual);
            for s in ["挥手", "右键", "点播", "回应击掌", "窗沿", "摸一摸"] {
                assert!(!guide.contains(s), "{guide}");
            }
        }
        assert_eq!(step(h, 0), before);
        let perform = |i| unsafe { api::pv_perform(h, epoch(h), i) };
        assert_eq!(perform(u32::from(invite) + u32::from(manual)), api::INVALID);
        if manual {
            let index = u32::from(invite);
            let p = super::TestPack::new(&bytes);
            let mut buf = [0u8; 32];
            let n = unsafe { api::pv_pack_text(p.0, 7, index, buf.as_mut_ptr().cast(), 32) };
            assert_eq!(&buf[..n as usize], "挥手".as_bytes());
            assert_eq!(perform(index), 0);
            let f = step(h, 0);
            assert_eq!((f.event, f.physical), (Event::Manual.code(), 3));
            assert_eq!(step(h, 300).event, Event::Front.code());
        }
        if invite {
            assert_eq!(perform(0), 0);
            assert_eq!(step(h, 0).event, Event::Offer.code());
        } else {
            assert_eq!(command(h, 14), 0);
            for t in [0, 1200, 60_000] {
                let f = step(h, t);
                assert_eq!((f.event, f.base.next_ms), (Event::Front.code(), 0));
                assert_eq!(unsafe { api::pv_probe_intent(h, &f, 2) }, 0);
            }
        }
    }
}

#[test]
fn same_words_and_styles_survive_reordered_clips_and_new_names() {
    let mut changed: Value = serde_json::from_slice(GRID_B).unwrap();
    changed["displayName"] = json!("暗号乙");
    changed["defaultName"] = json!("暗号丙");
    changed["actions"].as_array_mut().unwrap().reverse();
    changed["manual"][0]["name"] = json!("暗号丁");
    let a = Chat::open(GRID_A);
    let b = Chat::open(&serde_json::to_vec(&changed).unwrap());
    let plain = Chat::open(&base_only());
    let authored: Value = serde_json::from_str(include_str!("../speech/zh-CN.json")).unwrap();
    for chat in [&a, &b, &plain] {
        assert_eq!(
            chat.text(1, 0),
            (authored["welcome"].as_str().unwrap().to_owned(), 1)
        );
        assert_eq!(
            unsafe { pv_rename(chat.0, epoch(chat.0), c"暗号戊".as_ptr()) },
            0
        );
    }
    for turn in 0..8 {
        for (category, (name, styles)) in [
            ("greet", [1, 6, 5, 3]),
            ("affection", [2, 6, 4, 2]),
            ("joke", [5, 4, 5, 3]),
        ]
        .into_iter()
        .enumerate()
        {
            let text = authored["replies"][name][turn % 4]["text"]
                .as_str()
                .unwrap();
            for chat in [&a, &b, &plain] {
                assert_eq!(
                    chat.next(category as u32),
                    (text.to_owned(), styles[turn % 4])
                );
            }
            if category == 0 {
                assert_eq!(step(a.0, 0).event, Event::ChatGreet.code());
                assert_eq!(step(b.0, 0).event, Event::ChatGreet.code());
                assert_eq!((step(a.0, 0).physical, step(b.0, 0).physical), (4, 6));
            }
            assert_eq!(step(plain.0, 0).event, Event::Front.code());
            assert_eq!(step(a.0, 400).event, Event::Front.code());
            assert_eq!(step(b.0, 400).event, Event::Front.code());
        }
    }
}

#[test]
fn utf8_capacity_epoch_and_field_failures_cannot_advance_a_cursor_or_start_a_motion() {
    let chat = Chat::open(GRID_B);
    let control = Chat::open(GRID_B);
    let expected = control.next(0);
    let mut bytes = [0xa5u8; 513];
    let mut style = 99;
    let buf = bytes.as_mut_ptr().cast();
    let idle = step(chat.0, 0);
    let e = epoch(chat.0);
    let length = expected.0.len() as u32;
    unsafe {
        assert_eq!(pv_reply_ex(chat.0, e, 0, buf, length, &mut style), 0);
        assert_eq!((style, bytes[0], bytes[length as usize]), (99, 0, 0xa5));
        assert_eq!(pv_reply_ex(chat.0, e + 1, 0, buf, 512, &mut style), 0);
        assert_eq!(pv_reply_ex(chat.0, e, 0, buf, 512, ptr::null_mut()), 0);
        assert_eq!(pv_reply_ex(chat.0, e, 3, buf, 512, &mut style), 0);
        for (field, index, cap) in [
            (1, 0, 1),
            (1, 1, 512),
            (7, 3, 512),
            (0, 0, 512),
            (9, 0, 512),
        ] {
            assert_eq!(
                pv_speech_text(chat.0, field, index, buf, cap, &mut style),
                0
            );
            assert_eq!(bytes[0], 0);
        }
        assert_eq!(pv_speech_text(chat.0, 1, 0, buf, 512, ptr::null_mut()), 0);
        assert_eq!(
            pv_speech_text(ptr::null_mut(), 1, 0, buf, 512, &mut style),
            0
        );
        assert_eq!(style, 99);
        assert_eq!(step(chat.0, 0), idle);
        assert_eq!(
            pv_reply_ex(chat.0, e, 0, buf, length + 1, &mut style),
            length
        );
        assert_eq!(&bytes[..length as usize], expected.0.as_bytes());
        assert_eq!(
            (style, bytes[length as usize], bytes[length as usize + 1]),
            (1, 0, 0xa5)
        );
        assert_eq!(step(chat.0, 0).event, Event::ChatGreet.code());
    }
    assert_eq!(chat.next(0), control.next(0));
}
