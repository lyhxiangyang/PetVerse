//! Official-pack witnesses. Only the initial seed and (for Companion)
//! starting mood, habits and energy of a closed synthetic profile are
//! fixed. Playback sees only the C API. No scheduler or event injection.
mod bubble;
mod chain;
mod companion;
mod host;
mod idle;
mod ledge;
mod motion;
mod raster;
mod roam;
mod speech;
mod touch;
mod witness;

use super::{FileDb, T, TestPack, command, epoch, identity, step};
use crate::{
    Handle, PvFrameEx, api, flags,
    life::{PvLifeSnapshot, pv_life_snapshot, pv_life_sync},
    pack, pv_adopt, pv_bounds, pv_cancel_drag, pv_close, pv_drag, pv_release_2d, pv_support,
    pv_windows,
    windows::PvWindow,
};
use host::Host;
use serde_json::{Value, json};
use std::{collections::BTreeSet, ffi::CString, fs, path::PathBuf};
use witness::Book;

struct Suite<'a> {
    book: &'a Book,
    size: u32,
    display: bool,
    trials: Vec<Value>,
}

impl Suite<'_> {
    fn scene(&mut self, name: &str, seed: i64, run: impl FnOnce(&mut Host<'_>)) {
        let mut h = Host::open(self, name, seed, T, T);
        run(&mut h);
        self.trials.push(h.report());
    }

    fn finish(self) {
        let mut seen = BTreeSet::new();
        let mut directions = BTreeSet::new();
        let mut details = BTreeSet::new();
        for trial in &self.trials {
            for row in trial["rows"].as_array().unwrap() {
                let code = row["event"].as_u64().unwrap() as u32;
                seen.insert(code);
                let flip = row["frames"][0]["left"].as_u64().unwrap() as u32;
                let left = self.book.faces_left(flip);
                directions.insert((code, left));
                let p = &row["param"];
                let item = match code {
                    1014 => format!("{}/{}", p["zone"], p["rect"]),
                    1016 => p["via"].to_string(),
                    1018 => p["menu"].to_string(),
                    1401..=1412 => p["line"].to_string(),
                    _ => String::new(),
                };
                details.insert((code, left, item));
            }
        }
        assert_eq!(seen, self.book.names.keys().copied().collect());
        for &code in &seen {
            // First entry always faces inward from the right. Horizontal
            // rides face the named side. Every other event needs both.
            for left in [true, false] {
                let expected = match code {
                    1115 | 1501 => left,
                    1502 => !left,
                    _ => true,
                };
                assert_eq!(
                    directions.contains(&(code, left)),
                    expected,
                    "{code} left={left}"
                );
            }
        }
        // Both sides for every rectangle, menu entry, announcement
        // and hover/menu offer. The independent PNG checker recomputes
        // the entire key set from the header and source manifests.
        let old = if self.book.name == "starmoon" {
            209
        } else {
            215
        };
        assert_eq!(directions.iter().filter(|(id, _)| *id < 1900).count(), 197);
        assert_eq!(directions.len(), 201);
        assert_eq!(details.iter().filter(|(id, ..)| *id < 1700).count(), old);
        assert_eq!(
            details.iter().filter(|(id, ..)| *id < 1800).count(),
            old + 20
        );
        assert_eq!(
            details.iter().filter(|(id, ..)| *id < 1900).count(),
            old + 24
        );
        assert_eq!(details.len(), old + 28);
        let clock = if self.display { "60hz" } else { "next" };
        let name = format!("{}-{}-{clock}", self.book.name, self.size);
        if let Some(dir) = std::env::var_os("PV_EVENT_COVERAGE") {
            let dir = PathBuf::from(dir);
            assert!(dir.is_absolute());
            fs::create_dir_all(&dir).unwrap();
            let mut dump = String::new();
            for trial in self.trials {
                let record = json!({
                    "format":1, "pack":self.book.name, "size":self.size, "clock":clock,
                    "manifest":self.book.digest,"atlas":self.book.source["sha256"]["atlas.png"],
                    "core":env!("CARGO_PKG_VERSION"), "platform":std::env::consts::OS,
                    "trial":trial
                });
                dump.push_str(&record.to_string());
                dump.push('\n');
            }
            fs::write(dir.join(format!("{name}.jsonl")), dump).unwrap();
        }
        println!(
            "{name}: {} events, {} event/direction pairs",
            seen.len(),
            directions.len()
        );
    }
}

fn replay(name: &'static str, bytes: &[u8]) {
    let book = Book::new(name, bytes);
    for size in [96, 104] {
        for display in [false, true] {
            let mut suite = Suite {
                book: &book,
                size,
                display,
                trials: Vec::new(),
            };
            motion::run(&mut suite);
            touch::run(&mut suite);
            speech::run(&mut suite);
            roam::run(&mut suite);
            ledge::run(&mut suite);
            chain::run(&mut suite);
            bubble::run(&mut suite);
            suite.finish();
        }
    }
}

#[test]
fn starmoon() {
    replay("starmoon", pack::BUNDLED);
}

#[test]
fn qingya() {
    replay("qingya", pack::QINGYA);
}
