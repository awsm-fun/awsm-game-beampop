//! How long the GPU takes, pass by pass, for the stats panel and the resolution
//! tuner. Only where there is `EXT_disjoint_timer_query_webgl2`: elsewhere the
//! panel says that it has no GPU time, and the tuner goes by the frame rate.

use std::cell::{Cell, RefCell};
use std::collections::VecDeque;

use awsm_renderer_stats::{PassTotals, ScopeTotal, TimingSource};
use web_sys::{WebGl2RenderingContext as Gl, WebGlQuery};

use crate::gpu::Gpu;

pub const PASSES: [&str; 3] = ["Scene", "Bloom", "Display"];
pub const SCENE: usize = 0;
pub const BLOOM: usize = 1;
pub const DISPLAY: usize = 2;

/// Frames under way at once: their times come back a few frames late.
const RING: usize = 4;
/// `EXT_disjoint_timer_query_webgl2`.
const TIME_ELAPSED: u32 = 0x88BF;
const GPU_DISJOINT: u32 = 0x8FBB;

#[derive(Clone, Copy, Default)]
struct Totals {
    frame_ms: f64,
    frames: u64,
    pass_ms: [f64; PASSES.len()],
}

thread_local! {
    static TOTALS: Cell<Totals> = const {
        Cell::new(Totals { frame_ms: 0.0, frames: 0, pass_ms: [0.0; PASSES.len()] })
    };
    static COUNTS: RefCell<(u64, [PassTotals; PASSES.len()])> = RefCell::default();
}

/// The totals so far, for awsm-renderer-stats.
pub struct Timings;

impl TimingSource for Timings {
    fn gpu_frame(&self) -> Option<(f64, u64)> {
        let totals = TOTALS.get();
        (totals.frames > 0).then_some((totals.frame_ms, totals.frames))
    }

    fn gpu_passes(&self) -> Vec<(String, f64)> {
        let totals = TOTALS.get();
        PASSES
            .iter()
            .zip(totals.pass_ms)
            .filter(|(_, ms)| *ms > 0.0)
            .map(|(name, ms)| ((*name).to_owned(), ms))
            .collect()
    }

    fn cpu_scopes(&self) -> Vec<ScopeTotal> {
        Vec::new()
    }

    fn pass_counts(&self) -> Option<(u64, Vec<(String, PassTotals)>)> {
        COUNTS.with_borrow(|(frames, passes)| {
            let passes = PASSES.iter().zip(passes);
            Some((
                *frames,
                passes.map(|(name, c)| ((*name).to_owned(), *c)).collect(),
            ))
        })
    }
}

/// One frame's draws, by pass: (passes, draws, instances).
pub fn count(passes: [(u64, u64, u64); PASSES.len()]) {
    COUNTS.with_borrow_mut(|(frames, totals)| {
        *frames += 1;
        for (total, (count, draws, instances)) in totals.iter_mut().zip(passes) {
            total.passes += count;
            total.draws += draws;
            total.instances += instances;
        }
    });
}

/// One frame's queries, and which of them it used.
#[derive(Default)]
struct Reading {
    queries: [Option<WebGlQuery>; PASSES.len()],
    used: [bool; PASSES.len()],
}

pub struct Timer {
    /// Not used by any frame now.
    free: Vec<Reading>,
    /// Oldest first.
    waiting: VecDeque<Reading>,
    /// This frame's.
    current: Option<Reading>,
}

impl Timer {
    pub fn new(gpu: &Gpu) -> Option<Self> {
        gpu.timing.then(|| Self {
            free: (0..RING).map(|_| Reading::default()).collect(),
            waiting: VecDeque::new(),
            current: None,
        })
    }

    /// Before a frame: takes in the times that have come back.
    pub fn begin_frame(&mut self, gl: &Gl) {
        // Something else had the GPU, or its clock changed: all of it is void.
        let void =
            !self.waiting.is_empty() && gl.get_parameter(GPU_DISJOINT).is_ok_and(|v| v.is_truthy());
        while let Some(reading) = self.waiting.front() {
            if !void {
                // They come back in order, so the last one says it for all.
                let queries = reading.queries.iter().zip(reading.used);
                let mut used = queries.filter_map(|(query, used)| query.as_ref().filter(|_| used));
                let Some(last) = used.next_back() else { break };
                let available = gl.get_query_parameter(last, Gl::QUERY_RESULT_AVAILABLE);
                if !available.is_truthy() {
                    break;
                }
                let time = |pass: usize| {
                    let query = reading.queries[pass].as_ref()?;
                    let time = gl.get_query_parameter(query, Gl::QUERY_RESULT).as_f64()?;
                    Some(time / 1e6)
                };
                add(std::array::from_fn(|pass| {
                    reading.used[pass].then(|| time(pass)).flatten()
                }));
            }
            self.free.extend(self.waiting.pop_front());
        }
        self.current = self.free.pop().map(|reading| Reading {
            used: Default::default(),
            ..reading
        });
    }

    /// Only one pass can be timed at a time.
    pub fn begin(&mut self, gl: &Gl, pass: usize) {
        let Some(reading) = &mut self.current else {
            return;
        };
        let query = &mut reading.queries[pass];
        if query.is_none() {
            *query = gl.create_query();
        }
        if let Some(query) = query {
            gl.begin_query(TIME_ELAPSED, query);
            reading.used[pass] = true;
        }
    }

    pub fn end(&mut self, gl: &Gl, pass: usize) {
        if self.current.as_ref().is_some_and(|r| r.used[pass]) {
            gl.end_query(TIME_ELAPSED);
        }
    }

    pub fn end_frame(&mut self) {
        self.waiting.extend(self.current.take());
    }
}

/// A frame's times in milliseconds. A pass that didn't run has none.
fn add(passes: [Option<f64>; PASSES.len()]) {
    let frame: f64 = passes.iter().flatten().sum();
    if frame > 5000.0 {
        return;
    }
    let mut totals = TOTALS.get();
    totals.frame_ms += frame;
    totals.frames += 1;
    for (total, ms) in totals.pass_ms.iter_mut().zip(passes) {
        *total += ms.unwrap_or(0.0);
    }
    TOTALS.set(totals);
}
