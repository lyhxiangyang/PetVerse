//! Draw the actual ABI cell at the requested size and flip. PNG decoding
//! uses the project's offline Node reader only when exporting evidence.
//! Plain cargo tests retain their pinned PNGs and require no Node runtime.
use super::*;
use std::{cell::RefCell, collections::HashMap, path::Path, process::Command};

struct Drawing {
    digest: String,
    alpha: Vec<u8>,
}

pub(super) struct Atlas {
    rgba: Vec<u8>,
    columns: usize,
    cache: RefCell<HashMap<(u32, usize, bool), Drawing>>,
}

impl Atlas {
    pub fn for_export(path: &Path, m: &Value) -> Option<Self> {
        std::env::var_os("PV_EVENT_COVERAGE")?;
        let output = Command::new("node")
            .current_dir(path)
            .args([
                "--input-type=module",
                "-e",
                r#"
                import { readFileSync } from 'node:fs';
                import { decode } from '../tools/png.mjs';
                process.stdout.write(decode(readFileSync('atlas.png')).data);
            "#,
            ])
            .output()
            .expect("Node 24 is required for offline raster export");
        assert!(
            output.status.success(),
            "{}",
            String::from_utf8_lossy(&output.stderr)
        );
        let columns = m["columns"].as_u64().unwrap() as usize;
        let rows = m["rows"].as_u64().unwrap() as usize;
        assert_eq!(m["cell"], 256);
        assert_eq!(output.stdout.len(), columns * rows * 256 * 256 * 4);
        Some(Self {
            rgba: output.stdout,
            columns,
            cache: RefCell::default(),
        })
    }

    fn pixel(&self, cell: usize, x: usize, y: usize) -> &[u8] {
        assert!(x < 256 && y < 256);
        let row = cell / self.columns * 256 + y;
        let offset = ((row * self.columns + cell % self.columns) * 256 + x) * 4;
        &self.rgba[offset..offset + 4]
    }

    pub fn draw(&self, f: &PvFrameEx, hit: Option<[f64; 2]>) -> String {
        let size = f.base.size as usize;
        let flip = f.base.facing_left != 0;
        let cell = f.physical as usize;
        assert!(matches!(size, 96 | 104) && f.base.facing_left <= 1);
        let mut cache = self.cache.borrow_mut();
        let drawing = cache.entry((f.physical, size, flip)).or_insert_with(|| {
            let src = |p| (2 * p + 1) * 128 / size;
            let mut rgba = Vec::with_capacity(size * size * 4);
            for y in 0..size {
                for x in 0..size {
                    let x = if flip { size - 1 - x } else { x };
                    rgba.extend_from_slice(self.pixel(cell, src(x), src(y)));
                }
            }
            assert!(rgba.chunks_exact(4).any(|p| p[3] > 0));
            Drawing {
                digest: witness::hash(&rgba),
                alpha: rgba.chunks_exact(4).map(|p| p[3]).collect(),
            }
        });
        if let Some([u, v]) = hit {
            let x = if flip { 1. - u } else { u };
            let source = self.pixel(cell, (x * 256.) as usize, (v * 256.) as usize);
            let point = |p: f64| (p * f.base.size) as usize;
            assert!(source[3] > 240 && drawing.alpha[point(v) * size + point(u)] > 240);
        }
        drawing.digest.clone()
    }
}
