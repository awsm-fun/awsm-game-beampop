// pole.c — moving the pole, and its carriage that goes up and down.
//
// The carriage pops balls. The pole, below it and above it, gets hurt. The
// carriage travels from end to end and back all by itself. The player can only
// hold it where it is; let go, it travels on the way it was going.

#include "game/pole.h"
#include "game/fx.h"

#include <math.h>

#include "game/maths.h"
#include "runtime/bridge.h"

static constexpr float STICK_DEAD_ZONE = 0.12f;

void pole_reset(game_pole *pole) {
    pole->velocity = VEC3_ZERO;
    pole->state = POLE_RISING;
    pole->carriage = CARRIAGE_LOW;
    pole->overdrive = 0.0f;
    pole->pace = 1.0f;
    pole->pace_left = 0.0f;
    pole->hurt = 0.0f;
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
        .hold = game->button || runtime_key_held(runtime, BRIDGE_KEY_SPACE),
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

static bool goes_up(const game_pole *pole) {
    return pole->state == POLE_RISING || pole->state == POLE_HELD_RISING;
}

static bool is_held(const game_pole *pole) {
    return pole->state == POLE_HELD_RISING || pole->state == POLE_HELD_FALLING;
}

static void hold_carriage(runtime_state *runtime, game_state *game, bool hold) {
    game_pole *pole = &game->pole;
    if (hold == is_held(pole)) {
        return;
    }
    bool up = goes_up(pole);
    if (hold) {
        pole->state = up ? POLE_HELD_RISING : POLE_HELD_FALLING;
        game->holds += game->phase == GAME_PHASE_PLAYING;
    } else {
        pole->state = up ? POLE_RISING : POLE_FALLING;
    }
    vec3 middle = pole->position;
    middle.y = pole->carriage + CARRIAGE_HEIGHT * 0.5f;
    vec3 way = {0.0f, up ? 1.0f : -1.0f, 0.0f};
    fx_play(runtime, GAME_FX_HOLD, middle, way, 1.0f, hold ? 1 : 0);
}

// It reached the cap or the foot, and goes back at once. What was left of the
// step is part of the way back, so its rhythm never drifts.
static void turn_around(runtime_state *runtime, game_state *game, bool top) {
    game_pole *pole = &game->pole;
    float end = top ? CARRIAGE_HIGH : CARRIAGE_LOW;
    pole->carriage = 2.0f * end - pole->carriage;
    pole->state = top ? POLE_FALLING : POLE_RISING;
    vec3 stop = pole->position;
    stop.y = top ? CARRIAGE_HIGH + CARRIAGE_HEIGHT : CARRIAGE_LOW;
    fx_play(runtime, GAME_FX_TURN, stop, (vec3){0.0f, top ? -1.0f : 1.0f, 0.0f}, 1.0f, 0);
}

static void move_carriage(runtime_state *runtime, game_state *game, float dt) {
    game_pole *pole = &game->pole;
    if (is_held(pole)) {
        return;
    }
    float way = CARRIAGE_SPEED * pole->pace * dt;
    pole->carriage += goes_up(pole) ? way : -way;
    if (pole->carriage >= CARRIAGE_HIGH && goes_up(pole)) {
        turn_around(runtime, game, true);
    } else if (pole->carriage <= CARRIAGE_LOW && !goes_up(pole)) {
        turn_around(runtime, game, false);
    }
}

void pole_set_pace(game_pole *pole, float pace) {
    pole->pace = pace;
    pole->pace_left = PACE_TIME;
}

void pole_start_overdrive(runtime_state *runtime, game_state *game) {
    game_pole *pole = &game->pole;
    pole->overdrive = OVERDRIVE_TIME;
    fx_play(runtime, GAME_FX_OVERDRIVE, pole->position, VEC3_UP, 1.0f, 0);
}

void pole_update(runtime_state *runtime, game_state *game, pole_input input, float dt,
                 float world_dt) {
    game_pole *pole = &game->pole;
    pole->hurt = fmaxf(0.0f, pole->hurt - dt);
    if (pole->overdrive > 0.0f) {
        pole->overdrive -= dt;
        if (pole->overdrive <= 0.0f) {
            pole->overdrive = 0.0f;
            pole->hurt = fmaxf(pole->hurt, OVERDRIVE_GRACE);
        }
    }
    if (pole->pace_left > 0.0f) {
        pole->pace_left -= world_dt;
        if (pole->pace_left <= 0.0f) {
            pole->pace_left = 0.0f;
            pole->pace = 1.0f;
        }
    }
    move_pole(game, input.move, dt);
    hold_carriage(runtime, game, input.hold);
    move_carriage(runtime, game, world_dt);
}

// ── Touching ───────────────────────────────────────────────────────────────

// A ball against an upright cylinder from `low` to `high`.
static bool touches(const game_state *game, const game_ball *ball, float radius, float low,
                    float high) {
    vec3 gap = vec3_flat(vec3_sub(ball->position, game->pole.position));
    float beside = fmaxf(0.0f, vec3_length(gap) - radius);
    float above = ball->position.y - clampf(ball->position.y, low, high);
    return beside * beside + above * above < ball->radius * ball->radius;
}

bool pole_carriage_touches(const game_state *game, const game_ball *ball) {
    const game_pole *pole = &game->pole;
    float low = pole->carriage;
    return touches(game, ball, CARRIAGE_RADIUS, low, low + CARRIAGE_HEIGHT) ||
           (pole->overdrive > 0.0f && touches(game, ball, BEAM_RADIUS, 0.0f, game->arena.y));
}

bool pole_bare_touches(const game_state *game, const game_ball *ball) {
    const game_pole *pole = &game->pole;
    return pole->overdrive <= 0.0f &&
           (touches(game, ball, POLE_RADIUS, 0.0f, pole->carriage) ||
            touches(game, ball, POLE_RADIUS, pole->carriage + CARRIAGE_HEIGHT, game->arena.y));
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
