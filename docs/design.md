# Beampop: the design

Buster Bros in a glass box. You drive a **carriage**, the glowing cylinder on a **pole** that slides
over the floor of a neon arena. Balls bounce around it. The carriage travels up and down the pole
without a rest, and all you can do about it is **hold** it where it is. Any ball that touches the carriage pops.
Any ball that touches the pole costs
you a heart.

The pictures the game grew from are in [concept/](concept/). How it looks is in [look.md](look.md).

## The one rule that makes it a game

**Only the carriage pops balls. The rest of the pole, below it and above it, gets hurt.** So it is
about timing and about where you stand: meet a ball where the carriage is about to be, hold it there
if you have to, or don't be there. A ball that touches both is popped.

## The arena

16 wide (x), 10 deep (z), 6.5 high (y), centred on the origin, floor at y = 0. The size is the
scale of the node `Arena` in `scene.toml`. The game and the renderer both read it from there.

## Controls

| Input | Effect |
| --- | --- |
| W A S D, arrows, left stick | move the pole, relative to the camera |
| Drag, right stick | orbit the camera; wheel or pinch zooms |
| Space held, or the button on a touch screen, or A or a trigger of a gamepad | the carriage stays where it is. Let go, it travels on the way it was going |
| Esc | pause |
| Enter | start, or go on |

## The balls

Unit: metres and seconds. Gravity is 12. A ball always has the same speed over the floor, and always bounces to
the same height: that of its size, give or take up to 0.7, which each ball gets when it appears. Nothing takes
that away, not even a touch by another ball.

**Balls are above the middle of the arena about half of the time.** The carriage is, too, so there is as much
to do for it at the top as at the bottom. The heights below are chosen for that.

| Size | Radius | Bounces to (centre) | Over the floor | Points | Pops into |
| --- | --- | --- | --- | --- | --- |
| S | 0.36 | 4.3 | 3.9 | 400 | nothing |
| M | 0.58 | 4.3 | 3.3 | 200 | 2 S |
| L | 0.88 | 4.3 | 2.7 | 100 | 2 M |
| XL | 1.3 | 4.4 | 2.2 | 50 | 2 L |

**The halves of a ball dash away from the pole**, each its own way, glowing. For 0.7 s nothing can touch
them, and they start at 2.5 times their speed. So popping a ball is never at once a second pop, or a hit: you see
where they go, and they come back later.

| Kind | Id | Looks like | What it does |
| --- | --- | --- | --- |
| Chrome | 0 | a mirror | the enemy. Splits when popped |
| Nova | 1 | glossy orange, burning inside | hurts you. Popped, it explodes and pops everything within 3.6 m: that is how you get big combos. Always M |
| Volt | 2 | glossy green, swirling | harmless. Popped, it gives **overdrive**: for 5 s all of the pole pops, and you sweep the arena |
| Heart | 3 | a pink soap bubble | harmless, slow and floating. Popped, it gives a heart back (or 2500 points when you have all three). Leaves after 14 s |
| Core | 4 | the boss: an armoured mirror with glowing seams | every fifth wave. Radius 1.5, takes 6 hits. Each hit throws out 2 S chrome balls and makes it faster. Its end is a nova that leaves 2 L. Bounces to 4.6, 1.9 over the floor and 0.25 more per hit. It can be hit once in 0.8 s, and does no harm meanwhile |
| Rush | 5 | a soap bubble with two golden arrows | harmless, floats like a Heart. Popped, the carriage goes at twice its speed for 8 s: more pops, less control. Leaves after 14 s |
| Drag | 6 | a soap bubble with a blue hourglass | the same at half the speed: easy to time, but the pole stays bare for longer |

## The pole

- Radius for hits: 0.15 pole, 0.65 carriage, 0.42 the whole pole in overdrive. Speed 8.5 m/s,
  reached and lost in 0.045 s: a key is a move.
- The carriage is 1.25 high. Its lower edge travels between 0.5 and 4.7 at 5 m/s: 0.84 s from end to
  end, and back at once. Its speed is always the same, so you can learn its rhythm.
- **Holding stops it at once, and letting go starts it at once,** the way it was going. There is no
  limit and no cost. Hammering the key only makes it slower. The bot checks that neither
  hammering, nor holding on for ever, nor doing nothing gets anywhere.
- Rush and Drag change its speed. The last one caught counts.
- It goes on from wave to wave, and so does overdrive. After overdrive nothing hurts for 0.6 s.
- Slow motion in the big moments slows the balls and the carriage, never the pole.
- Hurt: a heart is gone, the balls near by are pushed away, and for 2.2 s nothing can hurt you.
- It hangs from a trolley on a bridge that runs along the top of the box. The game keeps it 0.7 from
  the walls.

## Score

- Points for the size × the combo × up to 1.5 for height (1 at the floor, 1.5 at the ceiling).
- **Combo:** starts at 1, +1 for every pop, at most 9. Being hurt puts it back to 1.
- Wave cleared before the next one comes: 20 points for every second left, and 1000 if
  you weren't hurt in it. You get a heart
  back if one is missing.

## The waves

**A run has no end but the last heart.** The waves follow each other while you play: nothing stops, and
nothing that is good for you goes away.

- A wave is done when no ball that can hurt you is left. 1.6 s later the next one comes.
- Time up: the next wave comes anyway, on top of what is left.

The first five are written by hand and bring in one new thing after the other:

| Wave | Time | Starts with | Joins later |
| --- | --- | --- | --- |
| 1 | 60 | 1 L | |
| 2 | 75 | 2 L, 1 Nova | Volt after 4 s, Heart after 8 s |
| 3 | 90 | 2 L, 2 M, 1 Nova | Volt after 5 s, Heart after 9 s, Rush after 14 s |
| 4 | 105 | 1 XL, 1 L, 1 M, 2 Nova | Volt after 5 s and 25 s, Heart after 9 s, Drag after 12 s, Rush after 30 s |
| 5 | 135 | the Core | Nova after 8 s and then every 20 s (at most 1 at once), Volt after 10 s and 40 s, Heart after 14 s, Drag after 20 s, Rush after 32 s |

From wave 6 on each wave is made from a budget that grows, with a Rush or a Drag every 20 s. The dice
are the run's own, so no two runs are the same. The Core comes back in waves 10, 15 and so on.
A Volt, Heart, Rush or Drag stays out while there is still one of its kind.

A bot plays all of this in `app/tests/game/test_bot.c`: that is how the numbers were found, and how
to check new ones. Half of the good bot's runs end by wave 30 or so, half of the casual one's by wave 13.
Whoever only hammers, waits or holds on is gone in wave 2 or 3.

## The parts

| Part | Where | Does |
| --- | --- | --- |
| Game | `app/src/game/` | every rule on this page, the camera, the score |
| Stage | `renderer/src/stage/` | everything drawn in the arena: meshes, GLSL materials, effects |
| Page | `dom/` | the title, the HUD, the menus, input |

They share these tables. **Change them together.**

### Slots (game → stage)

Each driven object is a named node in `scene.toml`, and its pose slot is its `GAME_OBJ_*` id.

| Slot | Node | `size` | `params` |
| --- | --- | --- | --- |
| 0–31 | `Ball 00` … `Ball 31` | radius; 0 = no ball here | kind id · heat 0..1 (Nova: how close it is to the pole; Core: damage taken; others: flashes to 1 when hit and fades) · formed 0..1 (it appears over 0.6 s, and can't hurt or be popped before 1) |
| 32 | `Pole` | 1 | height of the carriage's lower edge · state (1 rising, 3 falling; held: 0 on its way up, 2 on its way down) · hurt 1..0 while it can't be hurt |
| 33 | `Stage` | 1 | danger 0..1 (last heart, or less than 10 s until the next wave) · overdrive left 1..0 · theme (wave − 1, or 0 on the title) |
| 34 | `Camera` | 1 | – |

`Arena` is only read: its scale is the size of the arena. A slot that starts or stops being used
is marked `teleported`.

### Effects (game → stage), `GAME_FX_*`

| Id | Name | where | direction | size | variant |
| --- | --- | --- | --- | --- | --- |
| 1 | BOUNCE | the point touched | normal of the wall or floor | ball radius | ball kind |
| 2 | POP | ball centre | velocity | ball radius | ball kind |
| 3 | BLAST | centre | – | blast radius | – |
| 4 | HOLD | the carriage, when it is held or let go | the way it goes: up or down | – | 1 held, 0 let go |
| 5 | TURN | cap or foot, when the carriage turns around there | back: down from the cap, up from the foot | – | – |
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
| 1 | HUD | score, combo, wave, pace (1..0: what is left of Rush, −1..0: of Drag), hearts, seconds until the next wave, overdrive 0..1, boss 0..1 (−1: no boss). Sent when any of them changes, and at most 20 times a second |
| 2 | PHASE | phase, wave |
| 3 | POP | screen x, screen y (both −1..1, y up), points, combo, kind, size (0 S … 3 XL, 4 Core) |
| 4 | COMBO_LOST | the combo that was lost |
| 5 | HURT | hearts left |
| 6 | HEAL | hearts, bonus points (0 if a heart came back) |
| 7 | OVERDRIVE | seconds |
| 8 | CLEARED | wave, time bonus, untouched bonus |
| 9 | RESULT | score, wave reached, best combo, pops, how often the carriage was held, hearts lost, seconds played |
| 10 | JOINED | kind: this kind of ball shows up for the first time in this run |
| 11 | FX | effect (the table above), screen x −1..1, size, variant, direction y. The same moment the stage gets it, for its sound. Not on the title |
| 12 | MOTION | carriage height, its state, speed of the pole 0..1, screen x. 30 times a second during a run |

Phases: 0 title, 1 get ready (only when a run begins, 1.8 s: balls form, the pole can move; from 0.7 s on, a press
starts it), 2 playing, 3 game over, 4 paused. A new wave is no phase: the page hears of it by the
effects WAVE_CLEAR and WAVE_START.

### Actions (page → game), `GAME_ACTION_*`

| Id | Name | Value |
| --- | --- | --- |
| 1 | START | wave to start at (1) |
| 2 | PAUSE | 1 pause, 0 go on |
| 3 | QUIT | back to the title |
| 4 | HOLD | 1 while the touch button or the gamepad's is down, 0 when it is let go |
| 5 | ASPECT | width / height of the view |
| 6 | SHAKE | camera shake 0..1 |
| 7 | SENSITIVITY | camera drag speed, 1 = normal |
| 8 | INVERT | 1 = dragging down looks up |

The page sends 5 to 8 again whenever the game starts (an app that was swapped forgets them).
