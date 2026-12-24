//! The render worker's life: start the renderer, load the scene, then draw a
//! frame per display refresh from whatever the app has published.
//!
//! Everything here runs on one thread, entered in four ways:
//!
//! * a message from the page ([`init`], [`resize`], [`kit_message`],
//!   [`attach`], [`detach`]);
//! * the asynchronous start-up that `init` kicks off ([`App::boot`]);
//! * the `requestAnimationFrame` callback ([`on_frame`]), once start-up is
//!   done;
//! * a [`Job`] ([`run_job`]): an anti-aliasing change, which may have to
//!   compile first.
//!
//! The [`Renderer`] itself is only ever touched from the frame callback (and
//! from start-up, before the first frame, and while a job has it away from the
//! frame loop). A message from the page changes what surrounds it — the canvas
//! size, which app is attached, the anti-aliasing wanted — and anything that
//! needs the renderer, such as an `attach`, waits for the next frame.

use std::cell::{Cell, RefCell};
use std::collections::VecDeque;

use awsm_renderer_kit_web::message::post_to_page;
use awsm_renderer_settings::{
    AaDefaults, AaMode, GpuInfo, ResolutionPolicy, SettingsConfig, SettingsOptions, SettingsToPage,
    SettingsToWorker,
};
use awsm_renderer_stats::{
    FrameInput, FrameReport, StatsCollector, StatsToPage, StatsToWorker, TimingSource,
};
use js_sys::SharedArrayBuffer;
use wasm_bindgen::prelude::*;
use web_sys::{DedicatedWorkerGlobalScope, OffscreenCanvas};

use crate::bridge::{Bridge, Command, Record};
use crate::camera;
use crate::draw::Renderer;
use crate::early;
use crate::gpu::{self, Gpu};
use crate::page;
use crate::scene::{self, Scene};
use crate::slots::Slots;
use crate::stage::{self, textures, Stage};
use crate::stats::{self, AppStats, Phase};
use crate::timing::Timings;

/// Frames drawn before the page is told the scene is on screen. The very
/// first frames after a load still have uploads settling; this is when the
/// picture is actually there, and the loading overlay can go.
const FRAMES_BEFORE_READY: u32 = 3;

/// The longest a frame waits for the app's steps, in milliseconds.
const APP_WAIT_MS: f64 = 3.0;

/// What the page's messages have asked for, and the running renderer.
#[derive(Default)]
struct State {
    /// The canvas handed over by `init`. Kept here so `resize` works at any
    /// time, including while the scene is still loading.
    canvas: Option<OffscreenCanvas>,
    /// The latest `attach` that has not been acted on yet.
    pending_attach: Option<AttachRequest>,
    /// The latest anti-aliasing change that has not been applied yet.
    pending_anti_alias: Option<AaMode>,
    /// Simple graphics (`simple`): how it stands, kept for a reload.
    simple: bool,
    /// Set while a [`Job`] runs. `app` is `None` for that time: the job owns
    /// the renderer across its awaits.
    busy: bool,
    /// A `detach` that arrived while `busy`, to be acted on when the job hands
    /// the renderer back.
    detach_while_busy: bool,
    /// `None` until start-up has finished, and while `busy`.
    app: Option<App>,
}

/// Work that needs the renderer to itself across awaits. The `App` is taken
/// out of [`STATE`] while it runs, so no frame is drawn, and the app thread,
/// which is woken by frames, simply sleeps. Page messages that arrive
/// meanwhile wait in `State` (see [`run_job`]).
enum Job {
    /// The page's Settings changed the anti-aliasing.
    AntiAlias(AaMode),
}

struct AttachRequest {
    memory: SharedArrayBuffer,
    bridge_ptr: u32,
}

thread_local! {
    static STATE: RefCell<State> = RefCell::new(State::default());

    /// The one `requestAnimationFrame` callback, created on first use and
    /// handed to the browser again after every frame.
    static FRAME_CALLBACK: Closure<dyn FnMut(f64)> = Closure::new(on_frame);

    /// This worker's global object, looked up once.
    static WORKER_SCOPE: DedicatedWorkerGlobalScope = js_sys::global().unchecked_into();

    /// The stats panel's numbers (awsm-renderer-stats), from the module's
    /// start: the page's `stats-view` and `stats-page` can arrive before the
    /// renderer exists.
    static STATS: RefCell<StatsCollector> = RefCell::new(StatsCollector::new(stats::config()));

    /// The GPU device is gone (`GPUDevice.lost`): nothing more can be drawn
    /// with it, so the frame loop stops and the page is told (`gpu-lost`).
    static DEVICE_LOST: Cell<bool> = const { Cell::new(false) };
}

/// Watches the device for loss (a driver reset, the GPU process restarting,
/// the browser reclaiming it). Without this the page sits on its last frame,
/// frozen, while every frame's commands fail against the dead device.
fn watch_device_lost(gpu: &Gpu) {
    let lost = gpu.device.lost();
    wasm_bindgen_futures::spawn_local(async move {
        let info = gpu::wait::<web_sys::GpuDeviceLostInfo>(lost.unchecked_into()).await;
        let reason = info.map_or_else(|err| err, |info| info.message());
        DEVICE_LOST.with(|lost| lost.set(true));
        tracing::warn!("the GPU device was lost ({reason}); drawing has stopped");
        page::post_gpu_lost(&reason);
    });
    // What the GPU's checks find wrong is wrong in every frame: once is enough.
    let seen = Cell::new(false);
    let complain = Closure::<dyn FnMut(JsValue)>::new(move |event: JsValue| {
        if !seen.replace(true) {
            let error = js_sys::Reflect::get(&event, &"error".into()).unwrap_or_default();
            tracing::error!("GPU: {}", gpu::say(&error));
        }
    });
    gpu.device
        .set_onuncapturederror(Some(complain.as_ref().unchecked_ref()));
    complain.forget(); // it is needed as long as the page lives
}

/// The Settings this project offers. MSAA everywhere: this picture is thin
/// bright lines on black that all move, and in one pass it is cheap, on a
/// phone too.
fn settings_config() -> SettingsConfig {
    SettingsConfig {
        modes: vec![AaMode::Off, AaMode::Msaa],
        defaults: AaDefaults {
            desktop: AaMode::Msaa,
            coarse: AaMode::Msaa,
            software: AaMode::Off,
        },
        // Everything here costs by the pixel, so on a phone fewer of them is what
        // helps most. The menus and the numbers are the page's: they stay sharp.
        resolution: ResolutionPolicy {
            min_scale: 0.3,
            coarse_start: 0.4,
            ..ResolutionPolicy::default()
        },
    }
}

/// Runs once, when the module starts: asks the GPU what the page needs to
/// size the canvas and pick the defaults, then posts `settings-options`
/// (the menu, the defaults, the resolution policy and that GPU probe) and
/// the stats panel's "starting…" report. The page sends `init` once it has
/// the options. The probe is a separate, lightweight adapter request, made
/// before the renderer builds its own device.
pub fn start() {
    wasm_bindgen_futures::spawn_local(async {
        let gpu = gpu::adapter()
            .await
            .map_or_else(GpuInfo::default, |adapter| GpuInfo {
                is_fallback: adapter.info().is_fallback_adapter(),
                max_texture_dim: adapter.limits().max_texture_dimension_2d(),
            });
        tracing::info!(
            "gpu: fallback adapter {}, largest 2D texture {}",
            gpu.is_fallback,
            gpu.max_texture_dim
        );
        post_to_page(&SettingsToPage::SettingsOptions(SettingsOptions::new(
            &settings_config(),
            Some(gpu),
        )));
        post_report(STATS.with_borrow(StatsCollector::placeholder));
    });
}

/// `{type: 'init'}`: start rendering to `canvas`. `base_url` is the absolute
/// URL of the site root; a worker cannot rely on relative URLs resolving
/// against the page.
pub fn init(
    canvas: OffscreenCanvas,
    base_url: String,
    width: u32,
    height: u32,
    anti_alias: AaMode,
) {
    let first = STATE.with(|state| {
        let mut state = state.borrow_mut();
        if state.canvas.is_some() {
            return false;
        }
        state.canvas = Some(canvas.clone());
        true
    });
    if !first {
        page::post_error("the renderer was sent `init` more than once");
        return;
    }
    resize(width, height);

    let base_url = if base_url.ends_with('/') {
        base_url
    } else {
        format!("{base_url}/")
    };
    wasm_bindgen_futures::spawn_local(async move {
        match App::boot(canvas, &base_url, anti_alias).await {
            Ok(app) => {
                STATE.with(|state| state.borrow_mut().app = Some(app));
                request_frame();
            }
            Err(message) => {
                page::post_error(&message);
                early::drop_all("the renderer did not start");
            }
        }
    });
}

/// `{type: 'resize'}`: the canvas's backing store should be `width` × `height`
/// device pixels. The renderer looks at the canvas every frame, so resizing the canvas is all there is to do.
pub fn resize(width: u32, height: u32) {
    // A canvas with a zero side has no surface to draw to. Keep the last good
    // size until the page reports a real one.
    if width == 0 || height == 0 {
        return;
    }
    STATE.with(|state| {
        if let Some(canvas) = &state.borrow().canvas {
            // Assigning a dimension discards the current drawing buffer even
            // when the value is unchanged, so only assign on a real change.
            if canvas.width() != width {
                canvas.set_width(width);
            }
            if canvas.height() != height {
                canvas.set_height(height);
            }
        }
    });
}

/// `{type: 'simple', on}`: simple graphics, from the next frame on.
pub fn simple(on: bool) {
    STATE.with(|state| state.borrow_mut().simple = on);
}

/// The kit's messages from the page: `anti-alias` (the page's Settings
/// changed the mode; applied by the next frame, or once start-up has
/// finished, and a newer change replaces one not applied yet), `taa-scale`
/// (there is no TAA here, so it means nothing), and the stats panel's `stats-view` and `stats-page`.
/// Anything else is reported.
pub fn kit_message(message: JsValue) {
    if let Some(parsed) = SettingsToWorker::from_js(&message) {
        match parsed {
            Ok(SettingsToWorker::AntiAlias { mode }) => STATE.with(|state| {
                let mut state = state.borrow_mut();
                state.pending_anti_alias = Some(mode);
            }),
            Ok(SettingsToWorker::Resize { width, height }) => resize(width, height),
            Ok(SettingsToWorker::TaaScale { .. }) => {}
            Err(err) => page::post_error(&format!("a settings message did not parse: {err}")),
        }
    } else if let Some(parsed) = StatsToWorker::from_js(&message) {
        match parsed {
            Ok(message) => STATS.with_borrow_mut(|stats| stats.handle(message)),
            Err(err) => page::post_error(&format!("a stats message did not parse: {err}")),
        }
    } else {
        tracing::warn!("render worker: ignoring an unknown kit message {message:?}");
    }
}

/// `{type: 'attach'}`: an app instance is running; its bridge block is at
/// byte offset `bridge_ptr` of `memory`. May arrive before the scene has
/// loaded, and again whenever the app is replaced.
pub fn attach(memory: JsValue, bridge_ptr: u32) {
    match memory.dyn_into::<SharedArrayBuffer>() {
        Ok(memory) => STATE.with(|state| {
            state.borrow_mut().pending_attach = Some(AttachRequest { memory, bridge_ptr });
        }),
        Err(_) => page::post_error(
            "attach: `memory` is not a SharedArrayBuffer (is the page cross-origin isolated?)",
        ),
    }
}

/// `{type: 'detach'}`: the app is going away. Stop touching its memory; the
/// scene stays on screen as it last was.
pub fn detach() {
    STATE.with(|state| {
        let mut state = state.borrow_mut();
        state.pending_attach = None;
        if let Some(app) = state.app.as_mut() {
            app.detach();
        } else if state.busy {
            state.detach_while_busy = true;
        }
    });
}

fn request_frame() {
    FRAME_CALLBACK.with(|callback| {
        let function = callback.as_ref().unchecked_ref();
        let requested = WORKER_SCOPE.with(|scope| scope.request_animation_frame(function));
        if let Err(err) = requested {
            page::post_error(&format!("requestAnimationFrame failed: {err:?}"));
        }
    });
}

/// The `requestAnimationFrame` callback. `frame_ms` is the browser's timestamp
/// for the frame being prepared.
fn on_frame(frame_ms: f64) {
    if DEVICE_LOST.with(Cell::get) {
        return; // the loop ends here: nothing can be drawn (watch_device_lost)
    }
    let job = STATE.with(|state| {
        let mut state = state.borrow_mut();
        let State {
            app,
            pending_attach,
            pending_anti_alias,
            simple,
            busy,
            ..
        } = &mut *state;
        let running = app.as_mut()?;
        running.set_simple(*simple);
        // An anti-aliasing change is applied instead of drawing a frame.
        let job = match pending_anti_alias.take() {
            Some(mode) => Job::AntiAlias(mode),
            None => {
                STATS.with_borrow_mut(|stats| running.frame(frame_ms, pending_attach, stats));
                return None;
            }
        };
        *busy = true;
        app.take().map(|app| (app, job))
    });
    // Started only now that STATE is released: the job borrows it again
    // when it hands the `App` back.
    if let Some((app, job)) = job {
        wasm_bindgen_futures::spawn_local(run_job(app, job));
    }
    request_frame();
}

/// Runs a [`Job`], then hands the `App` back to the frame loop, whether the
/// job worked or not (a failure has posted an `error`), so the page is never
/// left frozen. A `detach` that arrived meanwhile is acted on now; an
/// `attach`, an anti-aliasing change or a `resize` needs nothing special: the
/// first two wait in `State` for the next frame, and the canvas is resized
/// directly.
async fn run_job(mut app: App, job: Job) {
    match job {
        Job::AntiAlias(mode) => app.apply_anti_aliasing(mode).await,
    }
    STATE.with(|state| {
        let mut state = state.borrow_mut();
        if std::mem::take(&mut state.detach_while_busy) {
            app.detach();
        }
        state.busy = false;
        state.app = Some(app);
    });
}

/// The running renderer and everything that feeds it.
struct App {
    renderer: Renderer,
    /// For measuring how long a frame's work takes.
    performance: web_sys::Performance,
    scene: Scene,
    slots: Slots,
    /// The game's look.
    stage: Stage,
    /// Whether the picture is the simple one (see [`simple`]).
    simple: bool,
    /// The app's bridge block. `None` while no app is attached.
    bridge: Option<Bridge>,
    /// Whether an app has changed the scene since it was loaded: the `used`
    /// flag of the next SCENE_BEGIN. Set by the first command an app sends,
    /// cleared by a reload.
    scene_used: bool,
    /// The frame-clock time this renderer stored for the attached app at the
    /// start of the previous frame.
    /// `None` right after attaching.
    published_frame_us: Option<u32>,
    /// Scene records still to be handed to the app. They are queued here and
    /// moved into the ring as it has room, so a scene with more named nodes
    /// than the ring holds is still described completely.
    outbox: VecDeque<Record>,
    frames_drawn: u32,
    /// The renderer's GPU frame-time sample count last published to the
    /// bridge. Timestamp readbacks arrive a few frames late, so the totals are
    /// only written when a new sample has come in.
    gpu_samples_published: Option<u64>,
    /// The C app's group of the stats report (see [`AppStats`]).
    app_stats: AppStats,
    /// The previous frame's `requestAnimationFrame` timestamp, for the frame
    /// span the page's stats panel turns into missed frames.
    last_frame_ms: Option<f64>,
    /// Set while frames are failing, so a persistent failure is reported once
    /// rather than sixty times a second.
    render_failing: bool,
    warned_unknown_record: bool,
}

impl App {
    /// Makes the renderer on `canvas`, and the stage in it.
    async fn boot(
        canvas: OffscreenCanvas,
        base_url: &str,
        anti_alias: AaMode,
    ) -> Result<Self, String> {
        let performance = gpu::scope()
            .performance()
            .ok_or("the worker has no `performance` object")?;
        page::post_progress("render worker: requesting WebGPU device, fetching the scene…");
        // The network and the GPU's driver work side by side.
        let (gpu, scene, images) = futures::try_join!(
            Gpu::new(canvas),
            scene::fetch(base_url),
            textures::fetch(base_url)
        )?;
        watch_device_lost(&gpu);
        page::post_progress("compiling the materials…");
        let mut renderer = Renderer::new(
            gpu,
            &stage::LOOKS,
            &stage::ORDER,
            images,
            scene.post,
            stage::WORLD_WORDS,
            anti_alias,
        )
        .await?;
        page::post_progress("building the arena…");
        let stage = Stage::build(&mut renderer, &scene)?;
        page::post_progress("starting render loop…");

        Ok(Self {
            renderer,
            performance,
            scene,
            slots: Slots::new(0),
            stage,
            simple: false,
            bridge: None,
            scene_used: false,
            published_frame_us: None,
            outbox: VecDeque::new(),
            frames_drawn: 0,
            gpu_samples_published: None,
            app_stats: AppStats::default(),
            last_frame_ms: None,
            render_failing: false,
            warned_unknown_record: false,
        })
    }

    /// One display frame.
    fn frame(
        &mut self,
        frame_ms: f64,
        pending_attach: &mut Option<AttachRequest>,
        stats: &mut StatsCollector,
    ) {
        let work_start = self.performance.now();

        // The app is told about the scene only once the scene is on screen.
        if self.frames_drawn >= FRAMES_BEFORE_READY {
            if let Some(request) = pending_attach.take() {
                self.attach(request);
                // A new app's counters start from zero: the stats start over.
                self.app_stats.reset();
                post_report(stats.restart());
            }
        }

        // Phase timing for the stats panel, only while it shows the
        // renderer's breakdown (awsm-renderer-stats).
        stats.begin_frame(work_start);
        let timing = stats.renderer_detail();
        let performance = self.performance.clone();
        let mut lap = |phase: Phase| {
            if timing {
                stats.lap(phase as usize, performance.now());
            }
        };

        let mut late = false;
        let mut display_us = None;
        if let Some(bridge) = self.bridge.as_ref() {
            // Start the app on this frame's steps, and wait the moment they
            // take, so that this very frame shows them. The frame clock is
            // this frame's timestamp in microseconds, wrapped to 32 bits.
            let frame_us = (frame_ms * 1000.0).round() as u64 as u32;
            bridge.begin_frame(frame_us);
            // One step before the frame's time: the burst ends on a step at or
            // after that, so there is one on either side of it.
            let step_us = (1e6 / f64::from(bridge.step_hz())).round() as u32;
            let moment = frame_us.wrapping_sub(step_us);
            // The first frame after attaching has no burst to wait for.
            if self.published_frame_us.is_some() {
                bridge.wait_for(moment, APP_WAIT_MS, || self.performance.now());
                display_us = Some(moment);
            }
            self.published_frame_us = Some(frame_us);
        }

        let dt_ms = self
            .last_frame_ms
            .map_or(0.0, |last| (frame_ms - last).max(0.0));

        let mut reload = false;
        if let Some(bridge) = self.bridge.as_mut() {
            // Hand over as much of the scene description as the ring takes.
            while let Some(record) = self.outbox.front() {
                if !bridge.try_send(record) {
                    break;
                }
                self.outbox.pop_front();
            }

            // Act on what the app asked for since the last frame.
            while let Some(record) = bridge.receive() {
                match record.command() {
                    Command::Bind { slot, node } => {
                        self.scene_used = true;
                        self.slots.bind(&self.scene, slot, node);
                    }
                    Command::ReloadScene => {
                        // Anything the app sent after this is meant for the
                        // reloaded scene, so it stays in the ring until then.
                        reload = true;
                        break;
                    }
                    Command::Fx(event) => self.stage.play(&event),
                    Command::Unknown { kind } => {
                        if !self.warned_unknown_record {
                            self.warned_unknown_record = true;
                            tracing::warn!(
                                "skipping app-to-renderer records of unknown type {kind} \
                                 (is the renderer older than the app?)"
                            );
                        }
                    }
                }
            }

            // Move every bound node to that moment: poses interpolated between
            // the two steps around it.
            let (sample, held) = bridge.sample_at(display_us);
            late = held;
            self.slots.apply(&sample);
        }
        if reload {
            self.start_over();
        }
        lap(Phase::ReadApp);
        let canvas = &self.renderer.gpu.canvas;
        let (width, height) = (canvas.width() as f32, canvas.height() as f32);
        let dt = (dt_ms / 1000.0) as f32;
        let updated = self
            .stage
            .update(&mut self.renderer, &self.slots, dt, height);
        let (view, eye) = camera::view(&self.scene, &self.slots, width / height.max(1.0));
        lap(Phase::Stage);
        let drawn = updated.and_then(|()| self.renderer.draw(view, eye));
        lap(Phase::Render);
        match drawn {
            Ok(()) => {
                self.render_failing = false;
                self.frames_drawn = self.frames_drawn.saturating_add(1);
                if self.frames_drawn == FRAMES_BEFORE_READY {
                    page::post_ready();
                    // The scene is on screen: the stats warm up from here.
                    post_report(stats.mark_ready());
                }
            }
            Err(message) => {
                if !self.render_failing {
                    self.render_failing = true;
                    page::post_error(&format!("drawing a frame failed: {message}"));
                }
            }
        }

        // The frame's stats. (The app was already woken at the start of the
        // frame, whether or not the frame could be drawn: a rendering problem
        // should not also freeze the app.) The bridge block's renderer
        // counters stay up to date for anything that reads them; the stats
        // panel gets its numbers from the report below.
        let work_ms = self.performance.now() - work_start;
        if let Some(bridge) = self.bridge.as_mut() {
            if let Some((total_ms, count)) = Timings.gpu_frame() {
                if self.gpu_samples_published != Some(count) {
                    self.gpu_samples_published = Some(count);
                    // Both wrap at 2^32, like every counter in the stats.
                    bridge.set_gpu_totals((total_ms * 1000.0) as u64 as u32, count as u32);
                }
            }
            let work_us = work_ms * 1000.0;
            // Rounded per frame; the page divides whole seconds of these by a
            // refresh period, so sub-microsecond loss does not matter.
            let span_us = self
                .last_frame_ms
                .map_or(0.0, |last| ((frame_ms - last) * 1000.0).round());
            bridge.frame_presented(
                work_us.max(0.0) as u32,
                span_us.clamp(0.0, u32::MAX as f64) as u32,
                late,
            );
        }
        let input = FrameInput {
            late,
            ..FrameInput::new(frame_ms, work_ms)
        };
        if let Some(window) = stats.end_frame(input, &Timings) {
            let section = self.app_stats.section(stats, &window, self.bridge.as_ref());
            post_report(stats.report(&window, vec![section]));
        }
        // The app times its phases only while its group is open.
        if let Some(bridge) = self.bridge.as_ref() {
            bridge.set_detail(
                stats.is_open(stats::APP),
                stats.renderer_detail(),
                stats.is_open(awsm_renderer_stats::GPU),
            );
        }
        self.last_frame_ms = Some(frame_ms);
    }

    /// Simple graphics or everything (see [`simple`]).
    fn set_simple(&mut self, on: bool) {
        if on != self.simple {
            self.simple = on;
            self.stage.set_simple(&mut self.renderer, on);
        }
    }

    /// The app asked for the scene as it was loaded (`BRIDGE_CMD_RELOAD_SCENE`).
    /// Here that only takes forgetting who follows which slot.
    fn start_over(&mut self) {
        self.slots = Slots::new(self.bridge.as_ref().map_or(0, Bridge::pose_capacity));
        self.scene_used = false;
        self.outbox.clear();
        self.describe_scene();
    }

    /// Connects to an app instance's bridge block, replacing any previous one.
    fn attach(&mut self, request: AttachRequest) {
        // Whatever happens next, the previous app's memory is not read again.
        self.detach();

        let bridge = match Bridge::attach(&request.memory, request.bridge_ptr) {
            Ok(bridge) => bridge,
            Err(message) => {
                page::post_error(&format!("cannot attach to the app: {message}"));
                return;
            }
        };

        // A new app instance knows nothing of what the previous one set up, so
        // it gets the scene exactly as it was loaded.
        self.slots = Slots::new(bridge.pose_capacity());
        // The new app has published nothing for any earlier frame time.
        self.published_frame_us = None;
        // The new block's GPU totals start at zero; publish ours on the next
        // frame rather than waiting for the next sample.
        self.gpu_samples_published = None;

        self.describe_scene();
        self.bridge = Some(bridge);
    }

    /// Queues the scene description for the app: BEGIN, every named node,
    /// READY.
    fn describe_scene(&mut self) {
        let nodes = self.scene.nodes();
        self.outbox.push_back(Record::scene_begin(self.scene_used));
        self.outbox.extend(nodes.iter().map(|node| {
            Record::scene_node(
                node.name_hash,
                node.place.translation.to_array(),
                node.place.rotation.to_array(),
                node.place.scale.to_array(),
            )
        }));
        self.outbox
            .push_back(Record::scene_ready(nodes.len() as u32));
    }

    /// [`Job::AntiAlias`]: applies an anti-aliasing change. Only the first
    /// switch to a mode compiles anything. The page shows its overlay from the
    /// `aa-compile-*` messages (`aa-compile-done` is always posted).
    async fn apply_anti_aliasing(&mut self, mode: AaMode) {
        post_to_page(&SettingsToPage::AaCompileStart {
            mode,
            label: mode.label().to_owned(),
            compiles: self.renderer.compiles(mode),
        });
        let error = self.renderer.set_anti_aliasing(mode).await.err();
        if let Some(message) = &error {
            page::post_error(message);
        }
        post_to_page(&SettingsToPage::AaCompileDone {
            ok: error.is_none(),
            // What runs now: the old one if the new one failed.
            mode: self.renderer.anti_aliasing(),
            error,
            taa_fallback: None,
        });
    }

    /// Forgets the attached app. Everything it was driving stays where it is.
    fn detach(&mut self) {
        self.bridge = None;
        self.outbox.clear();
    }
}

/// Posts the stats panel's report.
fn post_report(report: FrameReport) {
    post_to_page(&StatsToPage::Stats(report));
}
