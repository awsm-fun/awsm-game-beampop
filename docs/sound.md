# Beampop: the sound

**In one sentence:** heavy glass, humming light and big machinery in a huge, dark hall, over a dark
synth pulse in A minor.

The sounds are two projects of the [AWSM audio editor](https://audio.awsm.fun), made of oscillators,
noise and filters. There are no recordings: the game renders every sound once when it starts, from
the project files, and then only plays the results.

| Project | Holds |
| --- | --- |
| `media/live/audio/effects/` | everything that answers to the game |
| `media/live/audio/music/` | the layers of the music |

`audio/` (Rust, with awsm-audio-player) renders them. `dom/audio/` decides what plays when, and has
**every level, pitch and timing in one file, `dom/audio/mix.js`**: tune the mix there, and the sounds
themselves in the editor.

## Rules for the projects

- The code finds a sound by its **name**. One named Sound for each row below. Helpers (instruments,
  parts) have names that start with `_`.
- Only the editor's own nodes: no audio files, no worklets. That keeps the download tiny.
- One-shots end in silence by themselves. Names that end in `_loop` are steady and **repeat exactly**
  after the time that `LOOPS` in `mix.js` says (4 s, the hall 8 s, the heart 1 s): the game cuts one
  round out of them, half a second in. So every movement in them has to fit into that time.
- Every one-shot peaks between −6 and −3 dBFS on its own, loops and music layers at about −12 dBFS
  RMS or less. How loud it is in the game is `mix.js`'s business. Nothing has an offset (DC).
- Room: a little hall of its own is fine for the big ones. Small, frequent ones stay dry and short.
- What pitches: the pops, `volt`, `heart` and the interface are tuned to A (110, 220, 440, 880 Hz), so that
  the game can play them up a scale over the music by playing them faster.

## Effects

| Name | About | What it is |
| --- | --- | --- |
| `beam_rise` | 0.5 s | The carriage is let go on its way up: an electric charge that climbs, a hard mechanical start |
| `beam_loop` | steady | A dense, warm hum with a shimmer. Clear while the carriage travels, a hint of it while it is held, brighter the higher it is |
| `beam_top` | 0.5 s | The carriage turns around: a heavy, damped steel clunk. Quiet, higher at the top than at the foot: the beat you time by |
| `beam_return` | 0.5 s | The carriage is let go on its way down: the charge falls |
| `beam_ready` | 0.12 s | The carriage is held: a small, precise click |
| `pop_s` `pop_m` `pop_l` `pop_xl` | 0.35 to 1.3 s | A mirror ball bursts. The bigger, the lower, longer and heavier: from a bright glass "tink" with a snap to a deep glass bell breaking. The snap comes first: it has to feel good a thousand times |
| `bounce_floor` | 0.2 s | A heavy glass ball on wet stone: soft, low, short |
| `bounce_glass` | 0.3 s | The same against a big pane: a faint ring |
| `clash` | 0.2 s | Two balls touch: a small, hard glass click |
| `spawn` | 0.7 s | A ball forms out of light: reversed, airy, ends on a soft point |
| `blast` | 2.2 s | The nova: a crack, a deep falling boom, burning debris, a tail in the hall |
| `volt` | 1.2 s | Overdrive starts: power that surges up a fifth and locks. Higher for Rush, lower for Drag |
| `overdrive_loop` | steady | While overdrive lasts: electric, alive, a bit dangerous |
| `overdrive_end` | 0.6 s | The power goes |
| `heart` | 1.2 s | A soap bubble bursts, then a warm chime of three notes going up |
| `hurt` | 0.9 s | The pole is hit: a low, wrong, buzzing metal hit. Nobody likes it, everybody knows it |
| `miss` | 0.35 s | Not played: the combo is only lost by being hurt, which has its own sound |
| `core_hit` | 1.4 s | The boss is hit: an anvil in a cathedral, with a plate that cracks |
| `core_end` | 3.5 s | The boss breaks: it swells, tears, and goes off bigger than `blast` |
| `wave_start` | 2.4 s | A wave of light runs through the hall: a deep whoosh outward, a low braam under it |
| `wave_clear` | 2.4 s | Relief: the same wave, but major and rising |
| `game_over` | 3.2 s | The lights go out: everything powers down |
| `victory` | 4 s | The boss's wave is done: a big, bright chord that opens |
| `tick` | 0.1 s | The last ten seconds, once a second |
| `heart_loop` | steady | Last heart: a slow, deep double beat, exactly 1.0 s apart |
| `motor_loop` | steady | The bridge moves: a heavy electric motor on steel tracks. Played faster and louder with speed |
| `hall_loop` | steady | The room: very low air, far machinery. Almost nothing |
| `ui_move` `ui_select` `ui_back` | 0.06 to 0.3 s | The menus: tiny glass touches, a confident press, a step back |

## Music

120 beats a minute, A minor. Every layer is one Sound with a sequence of **exactly 8 bars (16 s)** that
loops without a seam, and they all fit together in any combination: the game starts them at the same
moment and only turns them up and down. Chords, one a bar pair: Am, F, C, G (or a darker turn).

| Name | Plays | What it is |
| --- | --- | --- |
| `title_pad` | on the title | Wide, slow, mysterious: big chords that breathe |
| `pulse` | always in play | A muted, ticking sixteenth-note synth pulse: the engine |
| `bass` | from wave 1 | Dark, round, sidechained feel, leaves room for the booms |
| `drums` | from wave 2 | Tight electronic kit: deep kick, dry snare, fine hats |
| `arp` | from wave 3 | A glassy arpeggio, the melody of the game |
| `lead` | from wave 4, and high combos | A broad, heroic line over it |
| `boss_bass` `boss_drums` `boss_choir` | the boss, instead of `bass`, `drums`, `lead` | Heavier, half as fast in feel, menacing, with a choir-like pad |
