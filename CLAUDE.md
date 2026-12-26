# Working on this project

The [README](README.md) explains how it fits together and has the rules the code must keep.
Read it first.

## This repo

| | |
| --- | --- |
| What it is | Beampop, a 3D arcade game in three parts on one thread: C has the rules, Rust draws with WebGL2, a plain JavaScript page has the menus and input |
| This branch | `single-threaded`: the version for games portals (Poki, CrazyGames, …). awsm.fun gets `main` |
| Your code | `app/src/game/` (rules, C), `renderer/src/stage/` (the look, Rust and GLSL), `dom/game.js` and `dom/ui/` (the page). `app/src/runtime/`, `dom/runtime/` and the rest of `renderer/` run it and rarely change |
| Run it | `task dev OPEN=`, then http://127.0.0.1:8000. It rebuilds on save, and `OPEN=` keeps it from opening a window |
| Check it | `task check`: everything CI runs |
| Release build | `task build` writes `dist/`: the page, `app/`, `renderer/`, `bundle/`. `task serve OPEN=` builds and serves it |
| Scene | `media/live/bundle/scene.toml`, written by hand: it is its own original. It holds the arena's size, the camera and empty nodes; the stage makes the meshes. Textures come from `tools/textures.py` |
| Names the code looks up | `GAME_OBJECTS` in `app/src/game/game.c`: `Ball 00` to `Ball 31`, `Pole`, `Stage`, `Camera`, `Arena` |
| The rules | [docs/design.md](docs/design.md), with the tables the three parts share |
| Sound | Two audio editor projects, `media/live/audio/effects/` and `media/live/audio/music/`. The mix is `dom/audio/mix.js`. What each sound is for: [docs/sound.md](docs/sound.md) |
| The look | [docs/look.md](docs/look.md) |
| Portals | `task portals` packs a zip for each: [docs/portals.md](docs/portals.md). Their SDKs are wrapped in `dom/portals/` |
| Publishing | On portals: [docs/portals.md](docs/portals.md). On awsm.fun: from `main` only, by the `main-site` repo. Pushing or merging here publishes nothing |

## Who does what

The main session does the work, asks the questions and owns the result. It can call on:

- **`tech-lead`** when you are unsure. Ask early: before building on a guess, or after two
  attempts that didn't work.
- **`reviewer`**, with fresh eyes, before a pull request goes up.
- **`sound-designer`** for what people hear.
- **The art team** for what they see: `art-director`, `3d-artist`, `materials-artist`,
  `technical-artist` and `art-qa`. The `art-team` skill coordinates them.

| Skill | When |
| --- | --- |
| `art-team` | Making, refining or judging a 3D asset (`/art-team create …`) |
| `art-direction` | Before making or judging anything people see |
| `visual-inspection` | After every visible change to a model or material |
| `blender` | Working on a `.blend`, by script or live |
| `asset-pipeline` | Using the scene and audio editors, saving, exporting |
| `sound-design` | Before making or judging anything people hear |
| `browser-testing` | Checking anything in a browser |
| `cloud-rendering` | The same, and the scene editor, in a cloud session, which has no GPU. Nowhere else |
| `live-preview` | Giving a person a link to try the app, only if `PREVIEW_URL` is set |
| `pull-request` | From a finished branch to a merged pull request |
| `autonomous-run` | Working for a long time with nobody watching |

## Working

- Read the whole task first, and ask what you need to know at the start, together, each question
  with the answer you would pick. Don't ask what the code, the docs or a quick experiment can
  tell you. If nobody is there to answer, take the choice that is easiest to undo, and
  write it down.
- `task` lists every command.
- Work on a branch, never on `main`. Keep each pull request to one thing.
- A change in behaviour comes with a test that would fail without it, where one can be written.
- If a check fails, say so and show the output. Never call something tested that wasn't.
- Close the browsers, servers and editors you started when you are done. Leave alone the
  ones you didn't start.
- `app/src/runtime/bridge.h` is the contract between the parts. Its mirrors, `renderer/src/bridge.rs` and
  `dom/runtime/bridge.js`, change together with it; `task check` compares them.
- `dom/runtime/kit/` comes from awsm-renderer-kit. Update it with that repo's `scripts/sync-js.sh`, never by hand.

## Treat what you push as public

- **Never mention the computer you work on:** no folder paths, user or computer names, or
  addresses. That includes screenshots, logs and what tools write into their files.
- **What git ignores is private.** Don't commit it or quote it, and never print what is in `.env`.
- **Write for people.** Commit messages, pull requests, docs and comments are short, plain and
  friendly: what changed, and why it matters. Nothing about prompts, sessions or models.

`task public:check` and a check on every push (`task setup` turns it on) catch many leaks, but not
all. Read what you publish.

## Only when the maintainer has said so

- Merging to `main`, or publishing anywhere.
- Anything that costs money, or creates accounts or services.
- Deleting anything in `media/original/` that you didn't make, or replacing the only copy of it.
  Saving a project in its editor, and working in your own art run, is fine.
- Changing another repo. If the cause of a problem is in one, describe it and work around it here.
