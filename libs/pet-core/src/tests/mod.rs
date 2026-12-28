mod behavior;
mod bubbles;
mod climb;
mod content;
mod gestures;
mod manifest;
mod motion;
mod perform;
mod profile;
mod statistics;
mod transitions;
mod windows;

// Geometry only. Runtime images are generated in the native test harness.
const GRID_A: &[u8] = include_bytes!("../../../../assets/tests/fixtures/grid-a.json");
const GRID_B: &[u8] = include_bytes!("../../../../assets/tests/fixtures/grid-b.json");
