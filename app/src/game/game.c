// YOUR GAME: start here
//
// game.c — the hooks the runtime calls, and the phases of a run: title, get
// ready, playing, cleared, over, won, paused. The rules are in docs/design.md;
// game.h says which file has which part of them.

#include "game/game.h"
#include "game/fx.h"

#include <math.h>
#include <stdint.h>

#include "game/attract.h"
#include "game/balls.h"
#include "game/camera.h"
#include "game/maths.h"
#include "game/pole.h"
#include "game/rules.h"
#include "game/score.h"
#include "game/waves.h"
#include "runtime/bridge.h"
#include "runtime/runtime.h"

// ── Scene objects, by name ─────────────────────────────────────────────────

// Ten balls: TEN(1) is "Ball 10" to "Ball 19".
#define BALL(tens, ones)                                                                           \
    [GAME_OBJ_BALL_FIRST + tens * 10 + ones] = {.name = "Ball " #tens #ones, .driven = true}
#define TEN(tens)                                                                                  \
    BALL(tens, 0), BALL(tens, 1), BALL(tens, 2), BALL(tens, 3), BALL(tens, 4), BALL(tens, 5),      \
        BALL(tens, 6), BALL(tens, 7), BALL(tens, 8), BALL(tens, 9)

const runtime_object_def GAME_OBJECTS[GAME_OBJ_COUNT] = {
    TEN(0),
    TEN(1),
    TEN(2),
    BALL(3, 0),
    BALL(3, 1),
    [GAME_OBJ_POLE] = {.name = "Pole", .driven = true},
    [GAME_OBJ_STAGE] = {.name = "Stage", .driven = true},
    [GAME_OBJ_CAMERA] = {.name = "Camera", .driven = true},
    [GAME_OBJ_ARENA] = {.name = "Arena", .driven = false},
};
static_assert(GAME_BALL_COUNT == 32, "one row above per ball");

static constexpr float DRAG_ANGLE = 0.0055f;             // radians per pixel
static constexpr vec3 ARENA_SIZE = {16.0f, 6.5f, 10.0f}; // if the scene has none

// ── Phases ─────────────────────────────────────────────────────────────────

static void enter(runtime_state *runtime, game_state *game, game_phase phase) {
    game->phase = phase;
    game->phase_time = 0.0f;
    score_send_phase(runtime, game);
}

static void go_to_title(runtime_state *runtime, game_state *game) {
    balls_fade(game, BALLS_ALL);
    pole_reset(&game->pole);
    score_reset(game);
    game->hearts = HEARTS_MAX;
    game->wave = 1;
    game->endless = false;
    game->time_left = 0.0f;
    game->slow_left = 0.0f;
    attract_begin(game);
    enter(runtime, game, GAME_PHASE_TITLE);
}

static void begin_wave(runtime_state *runtime, game_state *game, int number) {
    balls_fade(game, BALLS_ALL);
    vec3 velocity = game->pole.velocity;
    pole_reset(&game->pole);
    game->pole.velocity = velocity;
    game->wave = number;
    game->endless = number > CAMPAIGN_WAVES;
    wave_plan(&game->plan, number);
    game->wave_clock = 0.0f;
    game->time_left = game->plan.time;
    game->untouched = true;
    game->slow_left = 0.0f;
    enter(runtime, game, GAME_PHASE_READY);
    fx_play(runtime, GAME_FX_WAVE_START, game->pole.position, VEC3_UP, 1.0f, (uint32_t)number);
}

static void start_run(runtime_state *runtime, game_state *game, int wave) {
    if (game->phase == GAME_PHASE_TITLE) {
        camera_default_view(&game->camera, game->aspect);
    }
    score_reset(game);
    game->hearts = HEARTS_MAX;
    game->kinds_seen = 0;
    begin_wave(runtime, game, wave < 1 ? 1 : wave);
}

static void clear_wave(runtime_state *runtime, game_state *game) {
    balls_fade(game, BALLS_ALL); // the harmless ones that are left
    game->pole.overdrive = fminf(game->pole.overdrive, 0.3f);
    game->pole.shot = false;
    rules_slow_down(game, 0.25f, 0.35f);
    score_cleared(runtime, game);
    fx_play(runtime, GAME_FX_WAVE_CLEAR, game->pole.position, VEC3_UP, 1.0f, (uint32_t)game->wave);
    enter(runtime, game, GAME_PHASE_CLEARED);
}

static void end_run(runtime_state *runtime, game_state *game) {
    pole_reset(&game->pole);
    fx_play(runtime, GAME_FX_GAME_OVER, game->pole.position, VEC3_UP, 1.0f, 0);
    enter(runtime, game, GAME_PHASE_OVER);
    score_send_result(runtime, game);
}

static bool can_pause(const game_state *game) {
    return game->phase == GAME_PHASE_READY || game->phase == GAME_PHASE_PLAYING ||
           game->phase == GAME_PHASE_CLEARED;
}

static void set_paused(runtime_state *runtime, game_state *game, bool paused) {
    if (paused && can_pause(game)) {
        game->paused_phase = game->phase;
        game->phase = GAME_PHASE_PAUSED;
    } else if (!paused && game->phase == GAME_PHASE_PAUSED) {
        game->phase = game->paused_phase;
    } else {
        return;
    }
    score_send_phase(runtime, game); // `phase_time` goes on where it stopped
}

// ── The scene ──────────────────────────────────────────────────────────────

void game_init(runtime_state *runtime, game_state *game) {
    (void)runtime;
    *game = (game_state){
        .aspect = 16.0f / 9.0f,
        .shake = 1.0f,
        .sensitivity = 1.0f,
    };
}

void game_scene_begin(runtime_state *runtime, game_state *game) {
    (void)runtime;
    // Everything starts again but the options.
    *game = (game_state){
        .aspect = game->aspect,
        .shake = game->shake,
        .sensitivity = game->sensitivity,
        .invert = game->invert,
        .random = 0xBEA3909u,
        .arena = ARENA_SIZE,
    };
    camera_reset(&game->camera);
    camera_default_view(&game->camera, game->aspect);
}

void game_scene_ready(runtime_state *runtime, game_state *game) {
    const runtime_object *arena = runtime_get_object(runtime, GAME_OBJ_ARENA);
    if (arena->found) {
        game->arena = arena->scale;
    }
    for (uint32_t i = 0; i < GAME_BALL_COUNT; ++i) {
        runtime_get_object(runtime, GAME_OBJ_BALL_FIRST + i)->size = 0.0f;
    }
    runtime_get_object(runtime, GAME_OBJ_POLE)->teleported = true;
    runtime_get_object(runtime, GAME_OBJ_CAMERA)->teleported = true;
    go_to_title(runtime, game);
}

// ── Input ──────────────────────────────────────────────────────────────────

void game_key(runtime_state *runtime, game_state *game, uint32_t key, bool down) {
    if (!down) {
        return;
    }
    if (key == BRIDGE_KEY_SPACE) {
        game->fire_tap = true;
    } else if (key == BRIDGE_KEY_ESCAPE) {
        set_paused(runtime, game, game->phase != GAME_PHASE_PAUSED);
    }
}

void game_look(runtime_state *runtime, game_state *game, float dx, float dy, float zoom) {
    (void)runtime;
    if (game->phase == GAME_PHASE_TITLE) {
        return; // the title has a view of its own
    }
    // As if you had the arena by the hand: it turns with the drag.
    float angle = DRAG_ANGLE * game->sensitivity;
    camera_drag(&game->camera, -dx * angle, (game->invert ? -dy : dy) * angle, zoom);
}

// The options count even before there is a scene. Returns false if `action`
// isn't one.
static bool set_option(game_state *game, uint32_t action, float value) {
    switch (action) {
    case GAME_ACTION_ASPECT:
        if (value > 0.0f && isfinite(value)) {
            game->aspect = clampf(value, 0.2f, 6.0f);
            if (!game->camera.touched) {
                camera_default_view(&game->camera, game->aspect);
            }
        }
        return true;
    case GAME_ACTION_SHAKE:
        game->shake = clampf(value, 0.0f, 1.0f);
        return true;
    case GAME_ACTION_SENSITIVITY:
        game->sensitivity = clampf(value, 0.05f, 10.0f);
        return true;
    case GAME_ACTION_INVERT:
        game->invert = value != 0.0f;
        return true;
    default:
        return false;
    }
}

void game_action(runtime_state *runtime, game_state *game, uint32_t action, float value) {
    if (set_option(game, action, value) || !runtime->scene_ready) {
        return;
    }
    switch (action) {
    case GAME_ACTION_START:
        start_run(runtime, game, (int)value);
        break;
    case GAME_ACTION_PAUSE:
        set_paused(runtime, game, value != 0.0f);
        break;
    case GAME_ACTION_QUIT:
        if (game->phase != GAME_PHASE_TITLE) {
            go_to_title(runtime, game);
        }
        break;
    case GAME_ACTION_CONTINUE:
        if (game->phase == GAME_PHASE_WON) {
            game->hearts = HEARTS_MAX; // well earned
            begin_wave(runtime, game, game->wave + 1);
        }
        break;
    case GAME_ACTION_FIRE:
        game->fire_held = value != 0.0f;
        game->fire_tap = game->fire_tap || game->fire_held;
        break;
    default:
        break;
    }
}

// ── The step ───────────────────────────────────────────────────────────────

static void drop_balls(game_state *game) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        if (ball->hovering) {
            ball->hovering = false;
            // The pole may have walked up to it meanwhile.
            ball->grace = fmaxf(ball->grace, 0.5f);
        }
    }
}

static void update_ready(runtime_state *runtime, game_state *game, float dt) {
    // Once the last phase's balls are gone, the new ones form one after the
    // other.
    if (game->phase_time > BALL_FADE_TIME && fmodf(game->phase_time, 0.12f) < dt) {
        wave_prepare(runtime, game);
    }
    if (game->phase_time >= READY_TIME) {
        drop_balls(game);
        enter(runtime, game, GAME_PHASE_PLAYING);
    }
}

static void update_playing(runtime_state *runtime, game_state *game, bool missed, float dt) {
    if (missed) {
        score_miss(runtime, game);
    }
    game->wave_clock += dt;
    game->time_left -= dt;
    game->seconds_played += dt;
    rules_update(runtime, game, dt);
    if (game->hearts > 0 && wave_is_over(game)) {
        clear_wave(runtime, game);
        return;
    }
    if (game->hearts > 0 && game->time_left <= 0.0f) {
        rules_time_up(runtime, game);
        game->time_left = game->hearts > 0 ? EXTRA_TIME : 0.0f;
    }
    if (game->hearts <= 0) {
        end_run(runtime, game);
        return;
    }
    wave_join(runtime, game);
}

// The arena is empty after winning: celebrate in it.
static void update_fireworks(runtime_state *runtime, game_state *game, float dt) {
    game->fireworks -= dt;
    if (game->fireworks > 0.0f) {
        return;
    }
    game->fireworks = random_between(game, 0.25f, 0.6f);
    vec3 where = {
        random_between(game, -0.42f, 0.42f) * game->arena.x,
        random_between(game, 0.3f, 0.85f) * game->arena.y,
        random_between(game, -0.42f, 0.42f) * game->arena.z,
    };
    uint32_t kind = (uint32_t)(random_unit(game) * 4.0f); // any but the Core
    fx_play(runtime, GAME_FX_POP, where, VEC3_ZERO, 0.88f, kind);
}

// `dt`: the world's time, which big moments slow down. `real_dt`: the player's,
// which nothing slows down: the pole answers at full speed, always.
static void update_world(runtime_state *runtime, game_state *game, float dt, float real_dt) {
    game->phase_time += dt;
    balls_update(runtime, game, dt);

    // The player has the pole, except on the title and when it is all over.
    pole_input input = {0};
    if (game->phase == GAME_PHASE_TITLE) {
        input = attract_update(runtime, game, dt);
    } else if (game->phase != GAME_PHASE_OVER) {
        input = pole_read_input(runtime, game);
        // Ready before the count is over? Then it starts now.
        if (game->phase == GAME_PHASE_READY && input.tap && game->phase_time > READY_LEAST) {
            game->phase_time = fmaxf(game->phase_time, READY_TIME);
        }
    }
    bool missed = pole_update(runtime, game, input, game->phase == GAME_PHASE_OVER ? dt : real_dt);

    switch (game->phase) {
    case GAME_PHASE_TITLE:
        rules_update(runtime, game, dt);
        break;
    case GAME_PHASE_READY:
        update_ready(runtime, game, dt);
        break;
    case GAME_PHASE_PLAYING:
        update_playing(runtime, game, missed, dt);
        break;
    case GAME_PHASE_CLEARED:
        if (game->phase_time < CLEARED_TIME) {
            break;
        }
        if (game->wave == CAMPAIGN_WAVES) {
            enter(runtime, game, GAME_PHASE_WON);
            score_send_result(runtime, game);
        } else {
            begin_wave(runtime, game, game->wave + 1);
        }
        break;
    case GAME_PHASE_WON:
        update_fireworks(runtime, game, dt);
        break;
    default:
        break;
    }
}

static void publish_stage(runtime_state *runtime, game_state *game, float dt) {
    game_phase phase = game->phase == GAME_PHASE_PAUSED ? game->paused_phase : game->phase;
    float danger = 0.0f;
    if (phase == GAME_PHASE_PLAYING) {
        danger = game->hearts == 1 ? 0.6f : 0.0f;
        if (game->time_left < 10.0f) {
            danger = fmaxf(danger, 1.0f - 0.06f * game->time_left);
        }
    }
    game->danger = approachf(game->danger, danger, 2.0f * dt);
    runtime_object *stage = runtime_get_object(runtime, GAME_OBJ_STAGE);
    stage->size = 1.0f;
    stage->params[0] = game->danger;
    stage->params[1] = game->pole.overdrive / OVERDRIVE_TIME;
    stage->params[2] = phase == GAME_PHASE_TITLE ? 0.0f : (float)(game->wave - 1);
}

void game_update(runtime_state *runtime, game_state *game, float dt) {
    if (game->phase != GAME_PHASE_PAUSED) {
        float world_dt = dt;
        if (game->slow_left > 0.0f) {
            game->slow_left -= dt;
            world_dt *= game->slow_scale;
        }
        update_world(runtime, game, world_dt, dt);
        publish_stage(runtime, game, dt);
    }
    // The press that chose "go on" in the menu is not a shot either.
    game->fire_tap = false;
    camera_update(game, dt); // even while paused: you may look around
    score_update_hud(runtime, game, dt);
    fx_update(runtime, game, dt);

    balls_publish(runtime, game);
    pole_publish(runtime, game);
    camera_publish(runtime, game);
}
