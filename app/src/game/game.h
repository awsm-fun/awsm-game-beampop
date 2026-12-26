// YOUR GAME: start here
//
// game.h — what the runtime and the other files here need to know about
// Beampop: its objects, its events, its numbers and its state. The rules are
// written down in docs/design.md, and so are the tables that the page and the
// renderer share with this file.
//
//   game.c      the hooks the runtime calls, and the phases of a run
//   rules.c     what happens when carriage, pole, balls and blasts meet
//   balls.c     how balls form, bounce, collide and split
//   pole.c      moving the pole, the carriage's way up and down, holding it
//   waves.c     which balls join when
//   score.c     points, combo, and the numbers on the page
//   camera.c    where we look from
//   attract.c   the title's little show
//
// ── The contract with the runtime (app/src/runtime/runtime.h) ──────────────
//
// game.c defines the game_* hooks, and the runtime calls them; nothing else
// does. The runtime publishes every driven object's pose after game_update
// returns.

#ifndef GAME_H
#define GAME_H

#include <stdint.h>

#include "runtime/math3d.h"

// Fixed simulation rate, steps per second. The renderer reads it from the
// bridge header.
enum { APP_STEP_HZ = 120 };

// 1: saving a C file while `task dev` runs starts again from scene.toml.
// (0 would hand the scene over as the previous build left it.)
#define GAME_RELOAD_SCENE_ON_HOT_SWAP 1

// ── Scene objects ──────────────────────────────────────────────────────────
//
// Each id is matched to a node of media/live/bundle/scene.toml BY NAME
// (GAME_OBJECTS in game.c), and doubles as the object's pose slot.
enum { GAME_BALL_COUNT = 32 };

typedef enum game_object_id {
    GAME_OBJ_BALL_FIRST = 0, // "Ball 00" … "Ball 31"
    GAME_OBJ_POLE = GAME_BALL_COUNT,
    GAME_OBJ_STAGE,
    GAME_OBJ_CAMERA,
    GAME_OBJ_ARENA, // only read: its scale is the size of the arena
    GAME_OBJ_COUNT,
} game_object_id;

// ── Shared with the page and the renderer: see docs/design.md ──────────────

// Events for the page (dom/game.js).
enum {
    GAME_EVENT_HUD = 1,
    GAME_EVENT_PHASE = 2,
    GAME_EVENT_POP = 3,
    GAME_EVENT_COMBO_LOST = 4,
    GAME_EVENT_HURT = 5,
    GAME_EVENT_HEAL = 6,
    GAME_EVENT_OVERDRIVE = 7,
    GAME_EVENT_CLEARED = 8,
    GAME_EVENT_RESULT = 9,
    GAME_EVENT_JOINED = 10,
    GAME_EVENT_FX = 11,
    GAME_EVENT_MOTION = 12,
};

// Effects for the renderer (renderer/src/stage/).
enum {
    GAME_FX_BOUNCE = 1,
    GAME_FX_POP = 2,
    GAME_FX_BLAST = 3,
    GAME_FX_HOLD = 4,
    GAME_FX_TURN = 5,
    GAME_FX_HURT = 6,
    GAME_FX_WAVE_START = 7,
    GAME_FX_WAVE_CLEAR = 8,
    GAME_FX_GAME_OVER = 9,
    GAME_FX_SPAWN = 10,
    GAME_FX_OVERDRIVE = 11,
    GAME_FX_HEAL = 12,
    GAME_FX_CLASH = 13,
};

// What the page asks for.
enum {
    GAME_ACTION_START = 1,
    GAME_ACTION_PAUSE = 2,
    GAME_ACTION_QUIT = 3,
    GAME_ACTION_HOLD = 4,
    GAME_ACTION_ASPECT = 5,
    GAME_ACTION_SHAKE = 6,
    GAME_ACTION_SENSITIVITY = 7,
    GAME_ACTION_INVERT = 8,
};

typedef enum game_phase {
    GAME_PHASE_TITLE = 0,
    GAME_PHASE_READY = 1,
    GAME_PHASE_PLAYING = 2,
    GAME_PHASE_OVER = 3,
    GAME_PHASE_PAUSED = 4,
} game_phase;

typedef enum ball_kind {
    BALL_CHROME = 0,
    BALL_NOVA = 1,
    BALL_VOLT = 2,
    BALL_HEART = 3,
    BALL_CORE = 4,
    BALL_RUSH = 5, // the carriage goes faster for a while
    BALL_DRAG = 6, // and slower
    BALL_KIND_COUNT,
} ball_kind;

typedef enum ball_size {
    BALL_S = 0,
    BALL_M = 1,
    BALL_L = 2,
    BALL_XL = 3,
    BALL_BOSS = 4, // the Core's own
    BALL_SIZE_COUNT,
} ball_size;

typedef enum pole_state {
    POLE_HELD_RISING = 0, // held; let go, it rises
    POLE_RISING = 1,
    POLE_HELD_FALLING = 2, // held; let go, it falls
    POLE_FALLING = 3,
} pole_state;

// ── Tuning. Metres and seconds. ────────────────────────────────────────────

static constexpr float GRAVITY = 10.0f;

static constexpr int HEARTS_MAX = 3;
static constexpr int COMBO_MAX = 9;
static constexpr int OPENING_WAVES = 5; // written by hand; after them, made up
static constexpr int CORE_EVERY = 5;    // the boss comes in every fifth wave

static constexpr float READY_TIME = 1.8f;
static constexpr float READY_LEAST = 0.7f; // from then on, a press starts the wave
static constexpr float WAVE_REST = 1.6f;   // a breath between two waves; play goes on

static constexpr float BALL_FORM_TIME = 0.6f;
static constexpr float BALL_FADE_TIME = 0.4f;
static constexpr float BALL_SPLIT_GRACE = 0.25f; // a new ball can't hurt yet
// New halves dash away from the pole. Meanwhile they can neither hurt nor be
// popped by the carriage, so that a split is no instant reward or penalty.
static constexpr float BALL_DASH_TIME = 0.7f;
static constexpr float BALL_DASH_PACE = 2.5f;  // times its speed at first, then less and less
static constexpr float SPAWN_CLEARANCE = 3.5f; // from the pole to a new ball's surface

static constexpr float BLAST_RADIUS = 3.6f;
static constexpr float BLAST_FUSE = 0.12f; // from being caught in a blast to going off
static constexpr float OVERDRIVE_TIME = 5.0f;
static constexpr float HELPER_TIME = 14.0f; // then a Heart, Rush or Drag leaves
static constexpr int HEART_BONUS = 2500;
static constexpr int CORE_HITS = 6;
static constexpr float CORE_ARMOUR_TIME = 0.8f; // between two hits

// For hits, and in the player's favour: the pole a little thinner than it
// looks, the carriage a little wider.
static constexpr float POLE_RADIUS = 0.15f;
static constexpr float CARRIAGE_RADIUS = 0.65f;
static constexpr float BEAM_RADIUS = 0.42f; // the whole pole in overdrive
static constexpr float POLE_MARGIN = 0.7f;  // its foot stays this far from the walls
static constexpr float POLE_SPEED = 8.5f;
static constexpr float POLE_ACCEL_TIME = 0.045f; // hardly there: a key is a move
static constexpr float CARRIAGE_HEIGHT = 1.25f;
static constexpr float CARRIAGE_LOW = 0.5f; // its lower edge, at the foot
static constexpr float CARRIAGE_HIGH = 4.7f;
static constexpr float CARRIAGE_SPEED = 5.0f; // up and down without end
static constexpr float RUSH_PACE = 2.0f;      // times as fast
static constexpr float DRAG_PACE = 0.5f;
static constexpr float PACE_TIME = 8.0f;       // how long Rush and Drag last
static constexpr float OVERDRIVE_GRACE = 0.6f; // nothing hurts right after it
static constexpr float HURT_TIME = 2.2f;       // nothing can hurt you again for so long
static constexpr float PUSH_RADIUS = 4.0f;     // being hurt drives balls this near away

static constexpr float CAMERA_FOV = 0.70f; // vertical, as the scene's camera has it

// ── State ──────────────────────────────────────────────────────────────────

typedef struct game_ball {
    bool active;
    bool fresh;    // new in its slot since the last step
    bool fading;   // on its way out: touches nothing any more
    bool hovering; // hangs where it formed until the wave begins
    bool leaves;   // goes away by itself after `life` seconds
    ball_kind kind;
    ball_size size;
    float radius;
    float speed;  // over the floor, always
    float launch; // upwards off the floor: exactly enough for its height
    vec3 position;
    vec3 velocity;
    quat rotation;
    float formed; // 0..1; solid at 1
    float grace;  // seconds left in which it can't hurt, nor be popped by the carriage
    float dash;   // a new half: seconds left of its dash away from the pole
    float armour; // the Core: seconds until it can be hit again
    float heat;   // what the renderer sees, see docs/design.md
    float fuse;   // a Nova caught in a blast: seconds until it goes off (0 = not lit)
    float life;
    float age;
    float clash_quiet; // seconds until the next CLASH effect
    int hits;          // the Core: how many it has taken
} game_ball;

typedef struct game_pole {
    vec3 position;
    vec3 velocity;
    float yaw;
    pole_state state;
    float carriage;  // height of its lower edge
    float overdrive; // seconds left
    float pace;      // CARRIAGE_SPEED times this
    float pace_left; // seconds until it is 1 again
    float hurt;      // seconds left in which nothing hurts
} game_pole;

typedef struct game_camera {
    // What the player has set: where it orbits in play.
    float yaw;
    float pitch;
    float zoom; // 1 = the whole arena just fits
    // What is left to turn, per second: a drag runs out smoothly.
    float yaw_speed;
    float pitch_speed;
    float zoom_goal;
    bool touched;  // the player has turned it, so a new window shape leaves it alone
    float play;    // 0 on the title … 1 in play
    float time;    // for the title's swing and the shake
    float tremble; // 0..1
    vec3 follow;   // the pole's place, a little late
    // The result, as published.
    vec3 position;
    quat rotation;
    float look_yaw; // where "up" on the stick is
} game_camera;

// One ball that joins a wave.
typedef struct wave_entry {
    float at; // seconds after the wave began
    ball_kind kind;
    ball_size size;
    float every;   // > 0: joins again and again, but only one at a time
    bool required; // the wave isn't over before it came (wave_plan sets it)
} wave_entry;

enum { WAVE_ENTRIES_MAX = 32 };

typedef struct game_wave {
    float time;
    int count;
    uint32_t joined; // bit i: entry i has come
    wave_entry entries[WAVE_ENTRIES_MAX];
} game_wave;

enum { HUD_VALUES = 8, ATTRACT_BALLS = 6 };

typedef struct game_state {
    game_phase phase;
    game_phase paused_phase; // what goes on after the pause
    float phase_time;        // seconds in this phase
    uint32_t random;

    vec3 arena; // width, height, depth

    int wave;
    uint32_t seed; // of this run: no two have the same waves
    game_wave plan;
    float wave_clock;    // seconds since the wave began
    float time_left;     // until the next wave comes, whether this one is done or not
    float rest;          // > 0: this one is done, and the next comes in so many seconds
    float join_quiet;    // seconds until another ball may join
    bool untouched;      // not hurt in this wave
    float motion_age;    // since the last GAME_EVENT_MOTION
    uint32_t kinds_seen; // bit per kind, for GAME_EVENT_JOINED

    int hearts;
    int score;
    int combo;
    int best_combo;
    int pops;
    int holds;      // how often the carriage was held
    int hits_taken; // hearts lost
    float seconds_played;

    game_ball balls[GAME_BALL_COUNT];
    game_pole pole;
    game_camera camera;

    // Big moments run slower for a blink.
    float slow_left; // real seconds
    float slow_scale;

    bool button;  // the touch button or the gamepad's is down
    bool pressed; // since the last step
    float danger; // 0..1, for the stage

    // The numbers on the page as last sent.
    float hud[HUD_VALUES];
    bool hud_due; // send now, however recent the last was
    float hud_age;

    // The title's show.
    float attract_wait[ATTRACT_BALLS]; // seconds until this ball comes (back)
    int attract_slot[ATTRACT_BALLS];   // the ball in the show, or -1
    vec3 attract_goal;
    float attract_goal_time;

    // Options. They outlive a restart.
    float aspect;
    float shake;
    float sensitivity;
    bool invert;
} game_state;

#endif // GAME_H
