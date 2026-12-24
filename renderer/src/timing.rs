//! How long the GPU takes, from timestamps around the passes, for the stats
//! panel and the resolution tuner.

use std::cell::{Cell, RefCell};
use std::rc::Rc;

use awsm_renderer_stats::{PassTotals, ScopeTotal, TimingSource};
use js_sys::BigUint64Array;
use wasm_bindgen::prelude::*;
use web_sys::{GpuBuffer, GpuCommandEncoder, GpuQuerySet};

use crate::gpu::{call, object, say, usage, wait, Gpu};

pub const PASSES: [&str; 3] = ["Scene", "Bloom", "Display"];
pub const SCENE: usize = 0;
pub const BLOOM: usize = 1;
pub const DISPLAY: usize = 2;

const STAMPS: u32 = PASSES.len() as u32 * 2;
/// Readings under way at once: they come back a few frames late.
const RING: usize = 4;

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

struct Reading {
    buffer: GpuBuffer,
    busy: Rc<Cell<bool>>,
}

pub struct Timer {
    queries: GpuQuerySet,
    resolved: GpuBuffer,
    ring: Vec<Reading>,
    /// The one this frame writes to.
    current: Option<usize>,
}

impl Timer {
    pub fn new(gpu: &Gpu) -> Result<Option<Self>, String> {
        if !gpu.timing {
            return Ok(None);
        }
        let descriptor = object(&[("type", "timestamp".into()), ("count", STAMPS.into())]);
        let queries = gpu
            .device
            .create_query_set(descriptor.unchecked_ref())
            .map_err(|err| say(&err))?;
        let size = STAMPS as usize * 8;
        let resolved = gpu.buffer(size, usage::QUERY_RESOLVE | usage::COPY_SRC)?;
        let ring = (0..RING)
            .map(|_| {
                Ok(Reading {
                    buffer: gpu.buffer(size, usage::MAP_READ | usage::COPY_DST)?,
                    busy: Rc::default(),
                })
            })
            .collect::<Result<_, String>>()?;
        Ok(Some(Self {
            queries,
            resolved,
            ring,
            current: None,
        }))
    }

    pub fn begin(&mut self) {
        self.current = self.ring.iter().position(|reading| !reading.busy.get());
    }

    /// The `timestampWrites` of a render pass that starts or ends `pass`.
    pub fn writes(&self, pass: usize, starts: bool, ends: bool) -> Option<JsValue> {
        self.current?;
        let mut fields = vec![("querySet", JsValue::from(&self.queries))];
        if starts {
            fields.push(("beginningOfPassWriteIndex", (pass as u32 * 2).into()));
        }
        if ends {
            fields.push(("endOfPassWriteIndex", (pass as u32 * 2 + 1).into()));
        }
        Some(object(&fields))
    }

    pub fn resolve(&self, encoder: &GpuCommandEncoder) {
        let Some(current) = self.current else { return };
        encoder.resolve_query_set_with_u32(&self.queries, 0, STAMPS, &self.resolved, 0);
        // The two buffers are the same size.
        let _ = call(
            encoder,
            "copyBufferToBuffer",
            &[
                (&self.resolved).into(),
                0.into(),
                (&self.ring[current].buffer).into(),
                0.into(),
                (STAMPS * 8).into(),
            ],
        );
    }

    /// After the submit. `bloom`: whether that pass ran in this frame.
    pub fn read(&mut self, bloom: bool) {
        let Some(current) = self.current.take() else {
            return;
        };
        let reading = &self.ring[current];
        let (buffer, busy) = (reading.buffer.clone(), reading.busy.clone());
        busy.set(true);
        wasm_bindgen_futures::spawn_local(async move {
            let mapped = call(&buffer, "mapAsync", &[1.into()]);
            if let Ok(promise) = mapped {
                if wait::<JsValue>(promise.unchecked_into()).await.is_ok() {
                    if let Ok(range) = buffer.get_mapped_range() {
                        add(&BigUint64Array::new(&range).to_vec(), bloom);
                    }
                    buffer.unmap();
                }
            }
            busy.set(false);
        });
    }
}

fn add(stamps: &[u64], bloom: bool) {
    // A GPU that changes its clock may count backwards: that reading is void.
    let span = |from: usize, to: usize| {
        let (from, to) = (stamps[from], stamps[to]);
        (to >= from).then(|| (to - from) as f64 / 1e6)
    };
    let Some(frame) = span(0, DISPLAY * 2 + 1) else {
        return;
    };
    if frame > 5000.0 {
        return;
    }
    let mut totals = TOTALS.get();
    totals.frame_ms += frame;
    totals.frames += 1;
    for (pass, total) in totals.pass_ms.iter_mut().enumerate() {
        if pass != BLOOM || bloom {
            *total += span(pass * 2, pass * 2 + 1).unwrap_or(0.0);
        }
    }
    TOTALS.set(totals);
}
