// pole.c — moving the pole and firing its carriage.
//
// The carriage and the beam below it pop balls, above it the pole is bare and
// gets hurt. Held, the trigger sends the carriage up; let go, it comes back.

#include "game/pole.h"
#include "game/fx.h"

#include <math.h>

#include "game/maths.h"
#include "runtime/bridge.h"

static constexpr float STICK_DEAD_ZONE = 0.12f;

void pole_reset(game_pole *pole) {
    pole->velocity = VEC3_ZERO;
    pole->state = POLE_READY;
    pole->carriage = CARRIAGE_LOW;
    pole->rest = 0.0f;
    pole->again = false;
    pole->overdrive = 0.0f;
    pole->hurt = 0.0f;
    pole->shot = false;
    pole->shot_hit = false;
}

// ── Input ──────────────────────────────────────────────────────────────────

static float key_axis(const runtime_state *runtime, uint32_t plus, uint32_t plus_too,
                      uint32_t minus, uint32_t minus_too) {
    bool up = runtime_key_held(runtime, plus) || runtime_key_held(runtime, plus_too);
    bool down = runtime_key_held(runtime, minus) || runtime_key_held(runtime, minus_too);
    return (up ? 1.0f : 0.0f) - (down ? 1.0f : 0.0f);
}

pole_input pole_read_input(const runtime_state *runtime, const game_state *game) {
    float x = key_axis(runtime, BRIDGE_KEY_D, BRIDGE_KEY_RIGHT, BRIDGE_KEY_A, BRIDGE_KEY_LEFT);
    float y = key_axis(runtime, BRIDGE_KEY_W, BRIDGE_KEY_UP, BRIDGE_KEY_S, BRIDGE_KEY_DOWN);
    float stick = sqrtf(runtime->stick_x * runtime->stick_x + runtime->stick_y * runtime->stick_y);
    if (stick > STICK_DEAD_ZONE) {
        // From nothing at the edge of the dead zone, so that slow is possible.
        float scale = (stick - STICK_DEAD_ZONE) / (1.0f - STICK_DEAD_ZONE) / stick;
        x += runtime->stick_x * scale;
        y += runtime->stick_y * scale;
    }
    float length = sqrtf(x * x + y * y);
    if (length > 1.0f) { // diagonals are no faster
        x /= length;
        y /= length;
    }
    // As the player sees it: "up" is away from the camera.
    float c = cosf(game->camera.look_yaw);
    float s = sinf(game->camera.look_yaw);
    return (pole_input){
        .move = {x * c - y * s, 0.0f, -x * s - y * c},
        .held = game->fire_held || runtime_key_held(runtime, BRIDGE_KEY_SPACE),
        .tap = game->fire_tap,
    };
}

// ── Moving ─────────────────────────────────────────────────────────────────

static void move_pole(game_state *game, vec3 move, float dt) {
    game_pole *pole = &game->pole;
    vec3 change = vec3_sub(vec3_scale(move, POLE_SPEED), pole->velocity);
    float most = POLE_SPEED / POLE_ACCEL_TIME * dt;
    float length = vec3_length(change);
    if (length > most) {
        change = vec3_scale(change, most / length);
    }
    pole->velocity = vec3_add(pole->velocity, change);
    pole->position = vec3_add(pole->position, vec3_scale(pole->velocity, dt));

    float reach_x = game->arena.x * 0.5f - POLE_MARGIN;
    float reach_z = game->arena.z * 0.5f - POLE_MARGIN;
    if (fabsf(pole->position.x) > reach_x) {
        pole->position.x = copysignf(reach_x, pole->position.x);
        pole->velocity.x = 0.0f;
    }
    if (fabsf(pole->position.z) > reach_z) {
        pole->position.z = copysignf(reach_z, pole->position.z);
        pole->velocity.z = 0.0f;
    }
}

// ── The carriage ───────────────────────────────────────────────────────────

static void play_top(runtime_state *runtime, const game_state *game) {
    vec3 cap = {game->pole.position.x, CARRIAGE_HIGH + CARRIAGE_HEIGHT, game->pole.position.z};
    fx_play(runtime, GAME_FX_TOP, cap, VEC3_UP, 1.0f, 0);
}

// Ends the shot under way. Returns true if it popped nothing.
static bool end_shot(game_pole *pole) {
    bool missed = pole->shot && !pole->shot_hit;
    pole->shot = false;
    return missed;
}

// How high the next climb may go. All the way only from the foot, rested; less
// when it turns around on its way down; and after a miss just a hop. So every
// press does something at once, but hammering away covers little.
static float next_reach(const game_pole *pole) {
    if (pole->state == POLE_READY) {
        return pole->tired > 0.0f ? CARRIAGE_TIRED : CARRIAGE_HIGH;
    }
    return pole->shot && !pole->shot_hit ? CARRIAGE_TIRED : CARRIAGE_RELAUNCH;
}

// Returns true if this cuts short a shot that popped nothing.
static bool launch(runtime_state *runtime, game_state *game) {
    game_pole *pole = &game->pole;
    pole->reach = next_reach(pole);
    bool missed = end_shot(pole);
    if (missed) {
        pole->tired = MISS_REST_TIME;
    }
    pole->state = POLE_CLIMBING;
    pole->again = false;
    pole->hop = fminf(pole->carriage + CARRIAGE_HOP - CARRIAGE_LOW, pole->reach);
    pole->shot = game->phase == GAME_PHASE_PLAYING;
    pole->shot_hit = false;
    game->shots += pole->shot;
    fx_play(runtime, GAME_FX_FIRE, pole->position, VEC3_UP, 1.0f, 0);
    return missed;
}

// A press acts in the step it arrives, wherever the carriage is. Only holding
// on, which fires again by itself, has to wait. Returns true when a shot ended
// that popped nothing.
static bool move_carriage(runtime_state *runtime, game_state *game, pole_input input, float dt) {
    game_pole *pole = &game->pole;
    pole->tired = fmaxf(0.0f, pole->tired - dt);
    bool missed = false;
    bool falling = pole->state == POLE_RETURNING && pole->carriage < next_reach(pole);
    if (input.tap && (pole->state == POLE_READY || falling)) {
        missed = launch(runtime, game);
    } else if (input.tap) {
        pole->again = true; // still up there: as soon as it can
    }
    switch (pole->state) {
    case POLE_READY:
        pole->rest -= dt;
        if (input.held && pole->rest <= 0.0f) {
            (void)launch(runtime, game);
        }
        break;
    case POLE_CLIMBING:
        // Still held when it has rested: all the way up after all.
        if (pole->reach <= CARRIAGE_TIRED && input.held && pole->tired <= 0.0f) {
            pole->reach = CARRIAGE_HIGH;
        }
        pole->carriage = fminf(pole->carriage + CARRIAGE_UP_SPEED * dt, pole->reach);
        if (pole->carriage >= CARRIAGE_TIRED && pole->reach <= CARRIAGE_TIRED && input.held) {
            break; // it waits there
        }
        if (pole->carriage >= pole->reach) {
            pole->carriage = pole->reach;
            pole->state = POLE_TOP;
            pole->rest = CARRIAGE_TOP_TIME;
            if (pole->reach >= CARRIAGE_HIGH) {
                play_top(runtime, game);
            }
        } else if (!input.held && pole->carriage >= pole->hop) {
            pole->state = POLE_RETURNING;
        }
        break;
    case POLE_TOP:
        pole->rest -= dt;
        if (pole->rest <= 0.0f || !input.held) {
            pole->state = POLE_RETURNING;
        }
        break;
    case POLE_RETURNING:
        pole->carriage -= CARRIAGE_DOWN_SPEED * dt;
        if (pole->again && pole->carriage < next_reach(pole)) {
            missed = launch(runtime, game);
        } else if (pole->carriage <= CARRIAGE_LOW) {
            pole->carriage = CARRIAGE_LOW;
            pole->state = POLE_READY;
            missed = end_shot(pole);
            // Aiming pays: holding on blindly leaves the pole bare for longer.
            pole->tired = missed ? MISS_REST_TIME : 0.0f;
            pole->rest = missed ? MISS_REST_TIME : FIRE_REST_TIME;
        }
        break;
    }
    return missed;
}

void pole_start_overdrive(runtime_state *runtime, game_state *game) {
    game_pole *pole = &game->pole;
    pole->overdrive = OVERDRIVE_TIME;
    pole->shot = false; // whatever was under way is no miss any more
    pole->again = false;
    fx_play(runtime, GAME_FX_OVERDRIVE, pole->position, VEC3_UP, 1.0f, 0);
}

static void hold_overdrive(runtime_state *runtime, game_state *game, float dt) {
    game_pole *pole = &game->pole;
    if (pole->state == POLE_READY) {
        fx_play(runtime, GAME_FX_FIRE, pole->position, VEC3_UP, 1.0f, 0);
    }
    if (pole->carriage < CARRIAGE_HIGH) {
        pole->state = POLE_CLIMBING;
        pole->carriage += CARRIAGE_UP_SPEED * dt;
        if (pole->carriage >= CARRIAGE_HIGH) {
            pole->carriage = CARRIAGE_HIGH;
            play_top(runtime, game);
        }
    } else {
        pole->state = POLE_TOP;
    }
    pole->overdrive -= dt;
    if (pole->overdrive <= 0.0f) {
        pole->overdrive = 0.0f;
        pole->state = POLE_RETURNING;
    }
}

bool pole_update(runtime_state *runtime, game_state *game, pole_input input, float dt) {
    game_pole *pole = &game->pole;
    pole->hurt = fmaxf(0.0f, pole->hurt - dt);
    move_pole(game, input.move, dt);
    if (pole->overdrive > 0.0f) {
        hold_overdrive(runtime, game, dt);
        return false;
    }
    return move_carriage(runtime, game, input, dt);
}

// ── Touching ───────────────────────────────────────────────────────────────

// Overdrive covers all of it, the bare part and the cap too.
static bool is_all_beam(const game_pole *pole) {
    return pole->overdrive > 0.0f && pole->state == POLE_TOP;
}

// A ball against an upright cylinder from `low` to `high`.
static bool touches(const game_state *game, const game_ball *ball, float radius, float low,
                    float high) {
    vec3 gap = vec3_flat(vec3_sub(ball->position, game->pole.position));
    float beside = fmaxf(0.0f, vec3_length(gap) - radius);
    float above = ball->position.y - clampf(ball->position.y, low, high);
    return beside * beside + above * above < ball->radius * ball->radius;
}

bool pole_beam_touches(const game_state *game, const game_ball *ball) {
    const game_pole *pole = &game->pole;
    float edge = pole->carriage;
    float beam_top = is_all_beam(pole) ? game->arena.y : edge;
    return touches(game, ball, CARRIAGE_RADIUS, edge, edge + CARRIAGE_HEIGHT) ||
           touches(game, ball, BEAM_RADIUS, 0.0f, beam_top);
}

bool pole_bare_touches(const game_state *game, const game_ball *ball) {
    return !is_all_beam(&game->pole) &&
           touches(game, ball, POLE_RADIUS, game->pole.carriage + CARRIAGE_HEIGHT, game->arena.y);
}

// ── Publishing ─────────────────────────────────────────────────────────────

void pole_publish(runtime_state *runtime, const game_state *game) {
    runtime_object *object = runtime_get_object(runtime, GAME_OBJ_POLE);
    object->position = game->pole.position;
    object->rotation = quat_from_axis_angle(VEC3_UP, game->pole.yaw);
    object->size = 1.0f;
    object->params[0] = game->pole.carriage;
    object->params[1] = (float)game->pole.state;
    object->params[2] = game->pole.hurt / HURT_TIME;
}
