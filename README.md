# Beampop

**Buster Bros in a glass box.** A glowing cylinder runs up and down its pole without a
rest. Slide the pole, hold the cylinder at the right moment, pop the balls it touches, and keep them off
the rest of the pole. The waves never end: how far can you get?

![The title screen the game grew from](docs/concept/title.webp)

| Input | Effect |
| --- | --- |
| W A S D, arrows, left stick | move the pole |
| Hold Space, A, or the button on a touch screen | keep the cylinder where it is |
| Drag, right stick | orbit the camera; wheel or pinch zooms |
| Esc | pause |
| M | sound on and off |

It needs a browser with WebGL2. The rules are in [docs/design.md](docs/design.md).

It runs on three threads that share one block of memory: a C app has the rules, a Rust worker draws
with WebGL2 directly, and a plain JavaScript page has the menus and the input. It began as
[awsm-template-simple-multithreaded-c](https://github.com/awsm-fun/awsm-template-simple-multithreaded-c).

## The rules the code must keep

- `docs/design.md` has the tables the three parts share: slots, effects, events, actions. Change
  the table and all sides together.
- `app/src/runtime/bridge.h` is the memory they share. Its mirrors, `renderer/src/bridge.rs` and
  `dom/runtime/bridge.js`, change with it; `task check` compares them.
- The game never draws and the stage never decides. What the stage makes up (rings, splinters)
  never goes back to the game.
- The size of the arena is the scale of the node `Arena` in `scene.toml`, and nowhere else.
- Every line the shaders draw is at least a pixel wide (`bp_line` in `glsl/common.glsl`), so that
  nothing flickers.

## How it is drawn

The arena is a box, some spheres and a pole, so a view ray can be tested against all of it exactly.
`glsl/common.glsl` does that, and every material uses it: the chrome balls, the wet floor and the
metal mirror what is really there, also what is outside the picture. The neon and the beam are worked
out along the view ray as well, which keeps them smooth at any distance. Six small textures of masks
add the wear, made by `tools/textures.py`. All meshes are made when the game starts.

There is no engine. `renderer/src/draw.rs` draws everything in one pass into one HDR picture, one
draw call an object, solid things first and nearest first; then bloom, then the way to the screen
(`post.glsl`). The shaders are GLSL ES 3.00. A material is the body of a function, wrapped by
`shell.frag.glsl`.

| It uses, if it is there | Without it |
| --- | --- |
| `EXT_color_buffer_float` or `EXT_color_buffer_half_float` | It can't draw light brighter than white, so it says so and stops. This is the only one it needs |
| `EXT_clip_control` | Depth is as fine as usual, instead of finest far away |
| `EXT_texture_filter_anisotropic` | The floor's textures blur earlier in the distance |
| `KHR_parallel_shader_compile` | The shaders still compile side by side where the driver does that, but the worker stands still while it waits for them. The page doesn't |
| `EXT_disjoint_timer_query_webgl2` | The stats panel shows `n/a` for the GPU, and the resolution follows the frame rate alone |
| Four samples a pixel in 16-bit float pictures | The options offer no anti-aliasing |

A debug build (`task dev`) asks WebGL for errors after every frame; a release build only once, when it
has drawn everything for the first time. `tools/cloud/shot.mjs` asks in every frame of any build.

### Why raw WebGL2, and what the other branches are

We built the same game, with the same page, rules, materials and look, with three different
renderers, to compare them fairly. We decided to go with raw WebGL2, and that is what `main` has. All
further work on the game happens here.

The other versions stay as they were, for reference. They don't get the changes made since:

| Branch | How it draws |
| --- | --- |
| [`awsm-forward`](https://github.com/awsm-fun/awsm-game-beampop/tree/awsm-forward) | With the engine [awsm-renderer](https://github.com/awsm-fun/awsm-renderer), on WebGPU |
| [`raw-webgpu`](https://github.com/awsm-fun/awsm-game-beampop/tree/raw-webgpu) | With WebGPU directly, without an engine. The GLSL shaders here were carried over by hand from its WGSL, function by function |

## How it sounds

The effects and the music are two projects of the [AWSM audio editor](https://audio.awsm.fun), made of
oscillators, noise and filters: no recordings, so there is next to nothing to download. When the
game has started it renders each sound once, with the editor's own engine (`audio/`), and from then on
only plays the results. The music is nine loops that run in step; the wave, the combo and the last
heart turn them up and down. [docs/sound.md](docs/sound.md) says more.

To look at one wave: `?wave=3`. Without the page over it: `?shot`. With the loading log: `?debug`.
Settings can be reset with `?reset`, and `?aa=off` tries an anti-aliasing mode for one visit.

## Quick start

`task setup` checks for every tool except Task itself and prints the install
hint for any that is missing.

| Tool | Install hint (macOS, Homebrew) | Version used |
| --- | --- | --- |
| [Task](https://taskfile.dev) | `brew install go-task` | 3.53 |
| CMake and Ninja | `brew install cmake ninja` | 4.1, 1.13 |
| Emscripten (`emcc`) | `brew install emscripten`, or [emsdk](https://emscripten.org) | 7.0.0 |
| Node | `brew install node` (18 or newer) | 24 |
| watchexec | `brew install watchexec` | 2.3 |
| Rust (`cargo`, via rustup) | [rustup.rs](https://rustup.rs) | 1.100 stable |
| Rust wasm target | `rustup target add wasm32-unknown-unknown` | |
| wasm-bindgen CLI | `cargo install wasm-bindgen-cli --locked --version <locked>` | the version in `renderer/Cargo.lock` |
| wasm-opt (Binaryen) | `brew install binaryen` | 123 |
| clang-format (optional, for `task fmt`) | `brew install clang-format` | |

The wasm-bindgen CLI must match the `wasm-bindgen` version in
`renderer/Cargo.lock` exactly (`task setup` prints it). You also need a browser with WebGL2. No git
submodules.

```sh
task setup   # check the toolchain, configure the C build (writes the compile database clangd reads)
task dev     # build everything, serve at http://127.0.0.1:8000, open a browser, watch for changes
```

The first build compiles the dependencies too, once per Rust profile (dev and
release are separate). CI runs on Ubuntu.

## How it fits together

```mermaid
flowchart LR
    DOM["main thread: dom/<br/>plain JavaScript"]
    REN["render worker: renderer/<br/>Rust, WebGL2"]
    APP["app worker: app/<br/>C23, Emscripten"]
    subgraph BLOCK["bridge block, in the app's shared WebAssembly.Memory"]
        CLOCK["header: handshake, frame clock, section table"]
        SNAP["snapshot ring: a pose per slot, per step"]
        KEYS["ring: key events"]
        SCENE["ring: scene description"]
        CMDS["ring: BIND, RELOAD_SCENE"]
        EVENTS["ring: app events"]
        STATS["stats counters, timing table"]
    end
    DOM --> KEYS --> APP
    REN --> SCENE --> APP
    APP --> CMDS --> REN
    APP --> EVENTS --> DOM
    APP --> SNAP --> REN
    REN -- "frame time, wake" --> CLOCK --> APP
    APP --> STATS
    REN --> STATS
    STATS --> DOM
```

The layout is defined once, in `app/src/runtime/bridge.h`. `postMessage` is
only used at start-up and for rare events such as a Settings change, never
per frame.

* **The block lives in the C module's memory** because a wasm module can only
  address its own memory. The app is where you iterate, so it gets plain
  pointers; the page and the renderer use typed-array views.
* **Two wasm modules**, so the app worker can be replaced on its own while the
  renderer keeps running (the hot swap), and the renderer stays a
  single-threaded module on stable Rust. The C side uses `-pthread` only to
  get shared memory and atomics.
* **The app never receives messages.** `app_run()` in
  `app/src/runtime/web_main.c` never returns: it sleeps until a frame starts,
  runs that frame's steps, and sleeps again. Everything reaches it through
  the block.

```
app/src/game/                 every rule: balls, pole, waves, score, camera (C)
app/src/runtime/              the step loop, and bridge.h: the contract between the threads
app/tests/                    tests, and a bot that plays the game (test_bot.c)
renderer/src/stage/           the look: meshes, GLSL materials, textures, effects (Rust)
renderer/src/                 start-up, the frame loop, drawing (draw.rs), the bridge's other side
dom/game.js, dom/ui/          title, HUD, menus, input (plain JavaScript)
dom/audio/                    what sounds when; mix.js has every level of the mix
audio/                        renders the sounds in the page (Rust)
media/live/audio/             the sounds and the music: two audio editor projects
dom/runtime/                  boot, the workers; kit/ is awsm-renderer-kit's
media/live/bundle/            scene.toml: the arena's size, the camera; the textures
docs/design.md                the rules, and the tables the three parts share
docs/look.md                  what it should look like
docs/sound.md                 what it should sound like
tools/                        dev server, checks, textures.py
```

## One frame, start to finish

```mermaid
sequenceDiagram
    participant R as Renderer
    participant B as Bridge block
    participant A as App
    Note over R: frame N starts (requestAnimationFrame)
    R->>B: store frame_time_us, bump frame_tick
    B-->>A: wake (Atomics.notify)
    A->>A: run the whole 1/120 s steps since frame N-1
    A->>B: publish one snapshot per step, stamped with its time
    B-->>R: wake (the renderer waits for this, 3 ms at most)
    A->>B: sleep on frame_tick (memory.atomic.wait32)
    R->>B: copy the two snapshots around (frame N time minus one step)
    R->>R: move the scene, interpolate (lerp + slerp), then draw
```

This is Glenn Fiedler's ["Fix Your Timestep"](https://gafferongames.com/post/fix_your_timestep/)
split across two threads. The app always steps 1/120 s at a time
(`APP_STEP_HZ` in `app/src/game/game.h`), as many steps as the time since
the last frame pays for (`app/src/runtime/fixed_step.c`, gaps capped at
100 ms), and stamps
each snapshot with its moment on the frame clock. The renderer waits for them,
so that a key shows in the first frame after it, and draws "this
frame's time minus one step" between the two snapshots around it, so motion is
even whether a frame got one step or two. If the app has not published that
far, the renderer holds the newest snapshot and Stats counts a late frame
for the app.

## Day-to-day work

Leave `task dev` running. It serves `dist/` with the headers shared memory
needs, and four watchers each rebuild only their own part, so working on C
never runs cargo.

```mermaid
flowchart LR
    SAVE["you save a file"]
    SAVE --> WA["app/"] --> TA["task app:dev"]
    SAVE --> WR["renderer/"] --> TR["task renderer:dev"]
    SAVE --> WD["dom/"] --> TD["task dom:build"]
    SAVE --> WM["media/"] --> TM["task media:build"]
    TA -- "dist/app.stamp" --> SWAP["swap the app worker<br/>(no page reload)"]
    TR -- "dist/renderer.stamp" --> RELOAD["reload the page"]
    TD -- "dist/dom.stamp" --> RELOAD
    TM -- "dist/media.stamp" --> RELOAD
```

| You edit | What happens |
| --- | --- |
| `app/` | `task app:dev` (`wasm-dev` preset); only the app worker is swapped, 1 to 1.5 s after the save |
| `renderer/` | `task renderer:dev` (crate unoptimized, dependencies optimized, no wasm-opt); reload, 3 to 4 s after the save |
| `dom/`, `media/` | `task dom:build` / `task media:build` (copies); reload |

(Times are from an M1 Max MacBook.) A failed build leaves the page on the
last good build, with the error in the terminal, and the other watchers keep
going. `printf` from C shows in the browser console as `[app] …`.
Variables: `RELOAD=page` (reload instead of swap), `OPEN=` (no browser),
`PORT=9000`.

A hot-swapped app starts from scratch: the new one gets the scene as `scene.toml` has it. The WebGL
context and the page stay, and so do effects that are still running.

| Task | What it does |
| --- | --- |
| `task setup` | Check the toolchain, configure the C build so clangd works |
| `task dev` | Build, serve at http://127.0.0.1:8000, rebuild what changed on every save |
| `task build` | Release build of everything into a fresh `dist/` (`COI=0` leaves out the header shim) |
| `task serve` | Release build, then serve it (no watching) |
| `task test` | Build and run the app tests under node, including the bridge layout check |
| `task editors` | Run the servers that connect Claude Code to [scene.awsm.fun](https://scene.awsm.fun) and [audio.awsm.fun](https://audio.awsm.fun) (`.mcp.json` points at them) |
| `task check` | Everything CI runs: clean build and test of both C presets, renderer checks, and a syntax check of the page's JavaScript and that its kit copies match the pinned kit tag |
| `task fmt` / `task clean` | Format the C and Rust sources / delete all build output |

| Part | Tasks (`task --list` has them all) |
| --- | --- |
| app | `app:dev`, `app:release` (`-O3`), `app:test`, `app:check`, `app:setup`, `app:fmt`, `app:clean` |
| renderer | `renderer:dev`, `renderer:release` (LTO, wasm-opt), `renderer:check` (check, clippy, fmt), `renderer:fmt`, `renderer:clean` |
| other | `dom:build`, `media:build`, `dev:server` (serve `dist/` without building) |

## Deploying

The game goes to [awsm.fun/games](https://awsm.fun/games) through the `main-site` repo, which has the
tasks and the keys for it. There, `task cdn:publish -- beam-pop`:

1. finds this repo next to it, at `../games/beam-pop`. The folder has to have that name, which is the
   `slug` in `meta.json`
2. runs `task build` here, as it is on disk, so be on an up-to-date `main`
3. uploads `dist/` and `meta.json` to `cdn.awsm.fun`, and puts the site online again with the game in it

`meta.json` is the game's card on the site. The picture that shows when somebody shares the link is
`site/assets/share/beam-pop.jpg` in `main-site`. On the site the game runs in a frame.

## Limitations

* **Built and checked on a machine without a GPU.** Frame rate and feel on real hardware, and
  browsers other than Chrome, still need a look.
* **The sound was made by measuring, not by ear.** The first thing to do with it is listen, and turn
  the numbers in `dom/audio/mix.js`.
* **App state does not survive a hot swap**, and app memory is fixed at 32 MB (`app/CMakeLists.txt`).

## Licences and credits

Copyright 2022-2026 David Komer. The code is here to be read, and you may run it for yourself, for
anything that isn't commercial. You may not change it, pass it on or make money with it: that is the
[PolyForm Strict License 1.0.0](LICENSE.md). For anything else, please ask.

Versions from before this licence came with the MIT and Apache 2.0 licences, and still do.

These pieces of the repository keep licences of their own:

| Path | What | Licence |
| --- | --- | --- |
| `dom/runtime/kit/` | the page's side of [awsm-renderer-kit](https://github.com/awsm-fun/awsm-renderer-kit) | MIT OR Apache-2.0 |
| `dom/assets/fonts/` | Exo 2 and Montserrat | OFL-1.1 (texts next to them) |
| `tools/coi-serviceworker.js` | coi-serviceworker v0.1.7 | MIT |
