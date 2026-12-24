# Beampop: the design

Buster Bros in a glass box. You drive a **carriage**, the glowing cylinder on a **pole** that slides
over the floor of a neon arena. Balls bounce around it. Hold fire and the carriage races up the pole
with a **beam** below it, let go and it comes back down. Any ball that touches the carriage or the
beam pops. Any ball that touches the bare pole above it costs you a heart.

The pictures the game grew from are in [concept/](concept/). How it looks is in [look.md](look.md).

## The one rule that makes it a game

At every moment the pole has two parts. **The carriage and the beam below it pop balls. Above the
carriage the pole is bare, and gets hurt.** At rest the carriage sits at the foot and still pops what
rolls into it, but nearly all of the pole is bare.
So height matters: a low ball is safe to shoot late, a high one has to be shot early.

## The arena

16 wide (x), 10 deep (z), 6.5 high (y), centred on the origin, floor at y = 0. The size is the
scale of the node `Arena` in `scene.toml`. The game and the renderer both read it from there.

## Controls

| Input | Effect |
| --- | --- |
| W A S D, arrows, left stick | move the pole, relative to the camera |
| Drag, right stick | orbit the camera; wheel or pinch zooms |
| Space, or the button on a touch screen | hold: the carriage climbs. Let go: it comes back |
| Esc | pause |
| Enter | start, or go on |

## The balls

Unit: metres and seconds. A ball always bounces off the floor to the height that belongs to its
size, and always has the same speed over the floor, so a ball never runs out of energy.

| Size | Radius | Bounces to (centre) | Over the floor | Points | Pops into |
| --- | --- | --- | --- | --- | --- |
| S | 0.36 | 2.9 | 3.9 | 400 | nothing |
| M | 0.58 | 3.9 | 3.3 | 200 | 2 S |
| L | 0.88 | 4.9 | 2.7 | 100 | 2 M |
| XL | 1.3 | 5.0 | 2.2 | 50 | 2 L |

| Kind | Id | Looks like | What it does |
| --- | --- | --- | --- |
| Chrome | 0 | a mirror | the enemy. Splits when popped |
| Nova | 1 | glossy orange, burning inside | hurts you. Popped, it explodes and pops everything within 3.6 m: that is how you get big combos. Always M |
| Volt | 2 | glossy green, swirling | harmless. Popped, it gives **overdrive**: for 5 s the beam stays up over the whole pole, and you sweep the arena |
| Heart | 3 | a pink soap bubble | harmless, slow and floating. Popped, it gives a heart back (or 2500 points when you have all three). Leaves after 14 s |
| Core | 4 | the boss: an armoured mirror with glowing seams | wave 5. Radius 1.5, takes 6 hits. Each hit throws out 2 S chrome balls and makes it faster. Its end is a nova that leaves 2 L. Bounces to 4.6, 1.9 over the floor and 0.25 more per hit. It can be hit once in 0.8 s, and does no harm meanwhile |

## The pole

- Radius for hits: 0.2 bare, 0.42 beam, 0.6 carriage. Speed 8.5 m/s, reached and lost in 0.045 s: a key is a move.
- The carriage is 1.25 high. Its lower edge travels from 0.5 to 4.7. It climbs at 22 m/s for as long
  as fire is held, and at least up to 2.0, so that a tap is a useful hop. Let go, or at the top after
  0.15 s, it comes back just as fast, still lit.
- **A press always acts at once.** At the foot it launches; on the way down it turns the carriage
  around, up to 2.9 at most (from higher up, as soon as it is that low). After a climb that popped
  nothing it needs 0.55 s of rest at the foot: until then a press only makes a hop to 1.3 (and
  goes on up once rested, if held). That is what makes aiming pay: hammering away covers little.
- Slow motion in the big moments slows the balls, never the pole.
- Hurt: a heart is gone, the balls near by are pushed away, and for 2.2 s nothing can hurt you.
- It hangs from a trolley on a bridge that runs along the top of the box. The game keeps it 0.7 from
  the walls.

## Score

- Points for the size × the combo × up to 1.5 for height (1 at the floor, 1.5 at the ceiling).
- **Combo:** starts at 1, +1 for every pop, at most 9. A shot that pops nothing, or being hurt, puts
  it back to 1. Overdrive never counts as a miss.
- Wave cleared: 20 points for every second left, and 1000 if you weren't hurt in it.

## The waves

A wave is over when no ball that can hurt you is left. Time up: you lose a heart and get 30 s more.

| Wave | Time | Starts with | Joins later |
| --- | --- | --- | --- |
| 1 | 60 | 1 L | |
| 2 | 75 | 2 L, 1 Nova | Volt after 12 s, Heart after 20 s |
| 3 | 90 | 2 L, 2 M, 1 Nova | Volt after 10 s, Heart after 18 s |
| 4 | 105 | 1 XL, 1 L, 1 M, 2 Nova | Volt after 15 s and 50 s, Heart after 20 s |
| 5 | 135 | the Core | Nova after 15 s and then every 20 s (at most 1 at once), Volt after 25 s and 70 s, Heart after 35 s |

After wave 5 you have won. "Keep going" plays on from wave 6 without end: each wave is made from a
budget that grows, with a fixed seed per wave. The Core comes back in waves 10, 15 and so on.

A bot plays all of this in `app/tests/game/test_bot.c`: that is how the numbers were found, and how
to check new ones.

## The parts

| Part | Where | Does |
| --- | --- | --- |
| Game | `app/src/game/` | every rule on this page, the camera, the score |
| Stage | `renderer/src/stage/` | everything drawn in the arena: meshes, WGSL materials, effects |
| Page | `dom/` | the title, the HUD, the menus, input |

They share these tables. **Change them together.**

### Slots (game → stage)

Each driven object is a named node in `scene.toml`, and its pose slot is its `GAME_OBJ_*` id.

| Slot | Node | `size` | `params` |
| --- | --- | --- | --- |
| 0–31 | `Ball 00` … `Ball 31` | radius; 0 = no ball here | kind id · heat 0..1 (Nova: how close it is to the pole; Core: damage taken; others: flashes to 1 when hit and fades) · formed 0..1 (it appears over 0.6 s, and can't hurt or be popped before 1) |
| 32 | `Pole` | 1 | height of the carriage's lower edge (the beam ends there) · state (0 ready, 1 climbing, 2 at the top or overdrive, 3 coming back) · hurt 1..0 while it can't be hurt |
| 33 | `Stage` | 1 | danger 0..1 (last heart or last 10 s) · overdrive left 1..0 · theme (wave − 1, or 0 on the title) |
| 34 | `Camera` | 1 | – |

`Arena` is only read: its scale is the size of the arena. A slot that starts or stops being used
is marked `teleported`.

### Effects (game → stage), `GAME_FX_*`

| Id | Name | where | direction | size | variant |
| --- | --- | --- | --- | --- | --- |
| 1 | BOUNCE | the point touched | normal of the wall or floor | ball radius | ball kind |
| 2 | POP | ball centre | velocity | ball radius | ball kind |
| 3 | BLAST | centre | – | blast radius | – |
| 4 | FIRE | foot of the pole | up | – | – |
| 5 | TOP | cap, when the carriage arrives | up | – | – |
| 6 | HURT | where the ball touched the pole | away from the ball | ball radius | ball kind |
| 7 | WAVE_START | – | – | – | wave |
| 8 | WAVE_CLEAR | foot of the pole | – | – | wave |
| 9 | GAME_OVER | foot of the pole | – | – | – |
| 10 | SPAWN | ball centre | – | ball radius | ball kind |
| 11 | OVERDRIVE | foot of the pole | up | – | – |
| 12 | HEAL | foot of the pole | up | – | – |
| 13 | CLASH | where two balls touched | normal between them | smaller radius | – |

### Events (game → page), `GAME_EVENT_*`

`record.u(0)` is the id, `f(1..3)` a world position, `f(4)` and on the values.

| Id | Name | Values from `f(4)` |
| --- | --- | --- |
| 1 | HUD | score, combo, wave, waves (0 = endless), hearts, seconds left, overdrive 0..1, boss 0..1 (−1: no boss). Sent when any of them changes, and at most 20 times a second |
| 2 | PHASE | phase, wave |
| 3 | POP | screen x, screen y (both −1..1, y up), points, combo, kind, size (0 S … 3 XL, 4 Core) |
| 4 | MISS | the combo that was lost |
| 5 | HURT | hearts left, why (0 a ball, 1 time up) |
| 6 | HEAL | hearts, bonus points (0 if a heart came back) |
| 7 | OVERDRIVE | seconds |
| 8 | CLEARED | wave, time bonus, untouched bonus |
| 9 | RESULT | score, wave reached, best combo, pops, shots, shots that hit, seconds played, won 0/1 |
| 10 | JOINED | kind: this kind of ball shows up for the first time in this run |
| 11 | FX | effect (the table above), screen x −1..1, size, variant, direction y. The same moment the stage gets it, for its sound. Not on the title |
| 12 | MOTION | carriage height, its state, speed of the pole 0..1, screen x. 30 times a second during a run |

Phases: 0 title, 1 get ready (1.8 s: balls form, the pole can move; from 0.7 s on, firing starts the wave), 2 playing, 3 cleared (2.6 s),
4 game over, 5 won, 6 paused.

### Actions (page → game), `GAME_ACTION_*`

| Id | Name | Value |
| --- | --- | --- |
| 1 | START | wave to start at (1) |
| 2 | PAUSE | 1 pause, 0 go on |
| 3 | QUIT | back to the title |
| 4 | CONTINUE | after winning: go on without end |
| 5 | FIRE | 1 pressed, 0 let go (touch button) |
| 6 | ASPECT | width / height of the view |
| 7 | SHAKE | camera shake 0..1 |
| 8 | SENSITIVITY | camera drag speed, 1 = normal |
| 9 | INVERT | 1 = dragging down looks up |

The page sends 6 to 9 again whenever the game starts (an app that was swapped forgets them).
