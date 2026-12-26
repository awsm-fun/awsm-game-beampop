// balls.c — how balls form, bounce, collide and split.
//
// A ball never runs out of energy: each bounce off the floor launches it to
// the height of its size again, and it always crosses the floor at the speed
// of its size. Everything else only changes its direction.

#include "game/balls.h"
#include "game/fx.h"

#include <math.h>

#include "game/maths.h"

typedef struct size_def {
    float radius;
    float height; // of its centre, at the top of a bounce, give or take HEIGHT_SPREAD
    float speed;
} size_def;

// All of them bounce so high that they are above the middle of the arena about
// half of the time: the carriage finds as much to do up there as down here.
static const size_def SIZES[BALL_SIZE_COUNT] = {
    [BALL_S] = {0.36f, 4.3f, 3.9f},   [BALL_M] = {0.58f, 4.3f, 3.3f},
    [BALL_L] = {0.88f, 4.3f, 2.7f},   [BALL_XL] = {1.3f, 4.4f, 2.2f},
    [BALL_BOSS] = {1.5f, 4.6f, 1.9f},
};

// Each ball has a height of its own, so that they don't all turn at the same one
// and two halves don't bounce in step.
static constexpr float HEIGHT_SPREAD = 0.7f;
static constexpr float CORE_SPEED_UP = 0.25f; // per hit
static constexpr float FLOAT_SPEED = 1.1f;
static constexpr float FLOAT_HEIGHT = 2.6f; // bubbles float around here

// ── Counting ───────────────────────────────────────────────────────────────

bool ball_solid(const game_ball *ball) {
    return ball->active && !ball->fading && ball->formed >= 1.0f;
}

bool ball_kind_hurts(ball_kind kind) {
    return kind == BALL_CHROME || kind == BALL_NOVA || kind == BALL_CORE;
}

bool ball_kind_floats(ball_kind kind) {
    return kind == BALL_HEART || kind == BALL_RUSH || kind == BALL_DRAG;
}

int ball_slots(ball_kind kind, ball_size size, int hits) {
    if (kind == BALL_CORE) {
        // Two S for every hit but the last, which leaves two L.
        return 2 * (CORE_HITS - 1 - hits) + 2 * (1 << BALL_L);
    }
    return kind == BALL_CHROME ? 1 << size : 1;
}

int balls_slots(const game_state *game) {
    int slots = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &game->balls[i];
        if (ball->active) {
            slots += ball->fading ? 1 : ball_slots(ball->kind, ball->size, ball->hits);
        }
    }
    return slots;
}

int balls_hazards(const game_state *game) {
    int hazards = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &game->balls[i];
        hazards += ball->active && !ball->fading && ball_kind_hurts(ball->kind);
    }
    return hazards;
}

int balls_of_kind(const game_state *game, ball_kind kind) {
    int count = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &game->balls[i];
        count += ball->active && !ball->fading && ball->kind == kind;
    }
    return count;
}

// ── Coming and going ───────────────────────────────────────────────────────

static float launch_speed(const size_def *def, float higher) {
    return sqrtf(2.0f * GRAVITY * (def->height + higher - def->radius));
}

// The square of its speed up or down where it is now, on the arc that belongs
// to its size. Below 0: it is above that.
static float speed_left(const game_ball *ball) {
    return ball->launch * ball->launch - 2.0f * GRAVITY * (ball->position.y - ball->radius);
}

static int free_slot(const game_state *game) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        if (!game->balls[i].active) {
            return i;
        }
    }
    return -1;
}

static int ball_create(game_state *game, ball_kind kind, ball_size size, vec3 position,
                       vec3 direction) {
    int slot = free_slot(game);
    if (slot < 0) {
        return slot;
    }
    const size_def *def = &SIZES[size];
    float higher = kind == BALL_CORE ? 0.0f : random_between(game, -HEIGHT_SPREAD, HEIGHT_SPREAD);
    float speed = ball_kind_floats(kind) ? FLOAT_SPEED : def->speed;
    game->balls[slot] = (game_ball){
        .active = true,
        .fresh = true,
        .kind = kind,
        .size = size,
        .radius = def->radius,
        .speed = speed,
        .launch = launch_speed(def, higher),
        .position = position,
        .velocity = vec3_scale(direction, speed),
        .rotation = quat_identity(),
    };
    return slot;
}

int ball_spawn(runtime_state *runtime, game_state *game, ball_kind kind, ball_size size) {
    const size_def *def = &SIZES[size];
    float reach_x = game->arena.x * 0.5f - def->radius - 0.05f;
    float reach_z = game->arena.z * 0.5f - def->radius - 0.05f;
    vec3 pole = vec3_flat(game->pole.position);

    // The corner furthest from the pole is always far enough. Anywhere else
    // that is, and that leaves room between the balls, is nicer.
    vec3 best = {pole.x > 0.0f ? -reach_x : reach_x, 0.0f, pole.z > 0.0f ? -reach_z : reach_z};
    float best_room = -1.0f;
    for (int i = 0; i < 24; ++i) {
        vec3 spot = {random_between(game, -reach_x, reach_x), 0.0f,
                     random_between(game, -reach_z, reach_z)};
        float room = vec3_length(vec3_sub(spot, pole)) - def->radius;
        if (room < SPAWN_CLEARANCE) {
            continue;
        }
        room = 2.5f; // any more is no better
        for (int j = 0; j < GAME_BALL_COUNT; ++j) {
            const game_ball *other = &game->balls[j];
            if (other->active) {
                float gap = vec3_length(vec3_sub(spot, vec3_flat(other->position)));
                room = fminf(room, gap - other->radius - def->radius);
            }
        }
        if (room > best_room || best_room < 0.0f) {
            best_room = room;
            best = spot;
        }
    }
    best.y = ball_kind_floats(kind) ? FLOAT_HEIGHT
                                    : mixf(def->radius, def->height - HEIGHT_SPREAD, 0.9f);

    float angle = random_between(game, -PI, PI);
    int slot = ball_create(game, kind, size, best, (vec3){cosf(angle), 0.0f, sinf(angle)});
    if (slot >= 0) {
        game_ball *ball = &game->balls[slot];
        ball->leaves = ball_kind_floats(kind);
        ball->life = HELPER_TIME;
        // The pole may have come close while the ball was forming.
        ball->grace = BALL_FORM_TIME + BALL_SPLIT_GRACE;
        fx_play(runtime, GAME_FX_SPAWN, best, VEC3_ZERO, def->radius, (uint32_t)kind);
    }
    return slot;
}

// How much faster than its speed a half goes with `dash` seconds of it left.
static float dash_pace(float dash) {
    return 1.0f + (BALL_DASH_PACE - 1.0f) * dash / BALL_DASH_TIME;
}

// Where something ends up that goes straight and bounces between two walls.
static float fold(float at, float reach) {
    if (fabsf(at) > reach) {
        at = copysignf(2.0f * reach, at) - at;
    }
    return clampf(at, -reach, reach);
}

enum { SPLIT_WAYS = 24 }; // the directions that are tried

// How near a half gets to the pole on its way along `direction`, walls
// included, from the end of its dash until a moment later.
static float split_room(const game_state *game, vec3 where, vec3 direction, const size_def *def) {
    static constexpr float STEP = 0.1f;
    static constexpr float LOOK_AHEAD = 1.5f;
    float nearest = INFINITY;
    float way = 0.0f;
    for (float t = 0.0f; t < LOOK_AHEAD; t += STEP) {
        way += def->speed * dash_pace(fmaxf(0.0f, BALL_DASH_TIME - t)) * STEP;
        if (t + STEP < BALL_DASH_TIME) {
            continue;
        }
        vec3 at = {fold(where.x + direction.x * way, game->arena.x * 0.5f - def->radius), 0.0f,
                   fold(where.z + direction.z * way, game->arena.z * 0.5f - def->radius)};
        float gap = vec3_length(vec3_sub(at, vec3_flat(game->pole.position))) - def->radius;
        nearest = fminf(nearest, gap);
    }
    return nearest;
}

// Two ways out for the halves: well away from the pole, and apart, best
// sideways on screen.
static void split_ways(game_state *game, vec3 where, const size_def *def, vec3 ways[2]) {
    static constexpr float ENOUGH = 3.0f; // from the pole: any more is no better
    vec3 right = {cosf(game->camera.look_yaw), 0.0f, -sinf(game->camera.look_yaw)};
    vec3 way[SPLIT_WAYS];
    float room[SPLIT_WAYS];
    float start = random_between(game, -0.13f, 0.13f);
    for (int i = 0; i < SPLIT_WAYS; ++i) {
        float angle = start + (float)i * 2.0f * PI / (float)SPLIT_WAYS;
        way[i] = (vec3){cosf(angle), 0.0f, sinf(angle)};
        room[i] = fminf(ENOUGH, split_room(game, where, way[i], def));
    }
    float best = -INFINITY;
    for (int i = 0; i < SPLIT_WAYS; ++i) {
        for (int j = i + 1; j < SPLIT_WAYS; ++j) {
            float together = vec3_dot(way[i], way[j]); // 1 the same way .. -1 opposite
            if (together > 0.35f) {
                continue;
            }
            float seen = fabsf(vec3_dot(vec3_sub(way[i], way[j]), right)); // 0..2
            float worth = 2.0f * fminf(room[i], room[j]) + 0.5f * seen - 0.3f * together;
            if (worth > best) {
                best = worth;
                ways[0] = way[i];
                ways[1] = way[j];
            }
        }
    }
}

void ball_split(game_state *game, vec3 where, float from_radius, ball_size size) {
    const size_def *def = &SIZES[size];
    vec3 ways[2] = {{1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}};
    split_ways(game, where, def, ways);

    float reach_x = game->arena.x * 0.5f - def->radius;
    float reach_z = game->arena.z * 0.5f - def->radius;
    float top = game->arena.y - def->radius;
    float apart = fmaxf(from_radius * 0.5f, def->radius);
    for (int i = 0; i < 2; ++i) {
        vec3 direction = ways[i];
        vec3 spot = vec3_add(where, vec3_scale(direction, apart));
        spot.x = clampf(spot.x, -reach_x, reach_x);
        spot.z = clampf(spot.z, -reach_z, reach_z);
        spot.y = clampf(spot.y, def->radius, top);
        int slot = ball_create(game, BALL_CHROME, size, spot, direction);
        if (slot < 0) {
            return;
        }
        game_ball *ball = &game->balls[slot];
        // At once as high as it will always bounce.
        ball->velocity.y = sqrtf(fmaxf(0.0f, speed_left(ball)));
        ball->formed = 1.0f;
        ball->grace = BALL_DASH_TIME;
        ball->dash = BALL_DASH_TIME;
        ball->heat = 1.0f;
    }
}

void ball_send_away(game_ball *ball, vec3 from) {
    vec3 away = vec3_normalize(vec3_flat(vec3_sub(ball->position, from)));
    if (vec3_length(away) > 0.5f) {
        ball->velocity.x = away.x * ball->speed;
        ball->velocity.z = away.z * ball->speed;
    }
}

void ball_speed_up(game_ball *ball) {
    ball->speed += CORE_SPEED_UP;
}

void balls_fade(game_state *game, uint32_t kinds) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        if (ball->active && ((kinds >> ball->kind) & 1u) != 0) {
            ball->fading = true;
        }
    }
}

void ball_remove(game_ball *ball) {
    ball->active = false;
}

// ── Moving ─────────────────────────────────────────────────────────────────

// Effects only for what is really there.
static void play_bounce(runtime_state *runtime, const game_ball *ball, vec3 normal) {
    if (!ball->fading) {
        vec3 touched = vec3_sub(ball->position, vec3_scale(normal, ball->radius));
        fx_play(runtime, GAME_FX_BOUNCE, touched, normal, ball->radius, (uint32_t)ball->kind);
    }
}

// One axis along the floor: turns the ball around at the two walls.
static bool bounce_between(float *position, float *velocity, float reach) {
    if (fabsf(*position) <= reach) {
        return false;
    }
    bool outwards = *position * *velocity > 0.0f;
    *position = clampf(2.0f * copysignf(reach, *position) - *position, -reach, reach);
    if (outwards) {
        *velocity = -*velocity;
    }
    return outwards;
}

// Up and down along the exact parabola, so that a bounce always reaches the
// same height, whatever the step.
static void move_vertically(runtime_state *runtime, const game_state *game, game_ball *ball,
                            float dt) {
    float up = ball->velocity.y;
    float y = ball->position.y + up * dt - 0.5f * GRAVITY * dt * dt;
    if (y <= ball->radius) {
        // It touched the floor within this step: launch it from there and
        // fly for what is left of the step.
        float above = fmaxf(0.0f, ball->position.y - ball->radius);
        float until = (up + sqrtf(up * up + 2.0f * GRAVITY * above)) / GRAVITY;
        float rest = clampf(dt - until, 0.0f, dt);
        ball->position.y = ball->radius;
        play_bounce(runtime, ball, VEC3_UP);
        ball->position.y += ball->launch * rest - 0.5f * GRAVITY * rest * rest;
        ball->velocity.y = ball->launch - GRAVITY * rest;
        return;
    }
    ball->position.y = y;
    ball->velocity.y = up - GRAVITY * dt;
    float top = game->arena.y - ball->radius;
    if (y > top) {
        ball->position.y = top;
        if (ball->velocity.y > 0.0f) {
            ball->velocity.y = -ball->velocity.y;
            play_bounce(runtime, ball, (vec3){0.0f, -1.0f, 0.0f});
        }
    }
}

static void move_ball(runtime_state *runtime, const game_state *game, game_ball *ball, float dt) {
    float pace = dash_pace(ball->dash);
    ball->position.x += ball->velocity.x * pace * dt;
    ball->position.z += ball->velocity.z * pace * dt;
    if (bounce_between(&ball->position.x, &ball->velocity.x, game->arena.x * 0.5f - ball->radius)) {
        play_bounce(runtime, ball, (vec3){copysignf(1.0f, ball->velocity.x), 0.0f, 0.0f});
    }
    if (bounce_between(&ball->position.z, &ball->velocity.z, game->arena.z * 0.5f - ball->radius)) {
        play_bounce(runtime, ball, (vec3){0.0f, 0.0f, copysignf(1.0f, ball->velocity.z)});
    }
    if (ball_kind_floats(ball->kind)) {
        ball->position.y = FLOAT_HEIGHT + 0.5f * sinf(ball->age * 1.3f);
    } else {
        move_vertically(runtime, game, ball, dt);
    }

    // Roll with the way it travels, but lazily: it is in the air.
    vec3 axis = vec3_normalize((vec3){ball->velocity.z, 0.0f, -ball->velocity.x});
    float turn = 0.45f * ball->speed / ball->radius * dt;
    ball->rotation = quat_normalize(quat_mul(quat_from_axis_angle(axis, turn), ball->rotation));
}

// ── Ball against ball ──────────────────────────────────────────────────────

// Sends the ball up or down after a touch, with all the speed that belongs to
// its height: it loses nothing, however crowded the arena is. (One that was
// dropped from higher up keeps what it has until the floor.)
static void set_vertical(game_ball *ball, float up) {
    float now = ball->velocity.y * ball->velocity.y;
    ball->velocity.y = copysignf(sqrtf(fmaxf(speed_left(ball), now)), up);
}

// Gives the ball back its speed over the floor, never towards the other ball
// (`away` points away from it). So two balls part after every touch and can't
// stick, whatever the height they met at.
static void set_course(game_ball *ball, vec3 course, vec3 away) {
    float towards = -vec3_dot(course, away);
    if (towards > 0.0f) {
        course = vec3_add(course, vec3_scale(away, 2.0f * towards));
    }
    course = vec3_normalize(vec3_flat(course));
    if (vec3_length(course) < 0.5f) {
        course = away;
    }
    ball->velocity.x = course.x * ball->speed;
    ball->velocity.z = course.z * ball->speed;
}

static void collide(runtime_state *runtime, game_ball *a, game_ball *b) {
    vec3 between = vec3_sub(b->position, a->position);
    float reach = a->radius + b->radius;
    if (vec3_dot(between, between) >= reach * reach) {
        return;
    }
    vec3 normal = vec3_normalize(between);
    if (vec3_length(normal) < 0.5f) {
        normal = (vec3){1.0f, 0.0f, 0.0f};
    }
    float closing = vec3_dot(vec3_sub(a->velocity, b->velocity), normal);
    if (closing <= 0.0f) {
        return; // parting already
    }
    vec3 change = vec3_scale(normal, closing);
    vec3 a_after = vec3_sub(a->velocity, change);
    vec3 b_after = vec3_add(b->velocity, change);
    vec3 flat = vec3_normalize(vec3_flat(normal));
    if (vec3_length(flat) < 0.5f) { // one exactly above the other
        flat = vec3_normalize(vec3_flat(a->velocity));
    }
    set_course(a, vec3_flat(a_after), vec3_scale(flat, -1.0f));
    set_course(b, vec3_flat(b_after), flat);
    set_vertical(a, a_after.y);
    set_vertical(b, b_after.y);

    if (closing > 0.8f && a->clash_quiet <= 0.0f && b->clash_quiet <= 0.0f) {
        vec3 touched = vec3_add(a->position, vec3_scale(normal, a->radius));
        fx_play(runtime, GAME_FX_CLASH, touched, normal, fminf(a->radius, b->radius), 0);
        a->clash_quiet = 0.15f;
        b->clash_quiet = 0.15f;
        a->heat = fmaxf(a->heat, 0.4f);
        b->heat = fmaxf(b->heat, 0.4f);
    }
}

// Soap bubbles drift through everything.
static bool collides(const game_ball *ball) {
    return ball_solid(ball) && !ball->hovering && !ball_kind_floats(ball->kind);
}

// ── The step ───────────────────────────────────────────────────────────────

static void age_ball(const game_state *game, game_ball *ball, float dt) {
    ball->age += dt;
    ball->grace = fmaxf(0.0f, ball->grace - dt);
    ball->dash = fmaxf(0.0f, ball->dash - dt);
    ball->armour = fmaxf(0.0f, ball->armour - dt);
    ball->clash_quiet = fmaxf(0.0f, ball->clash_quiet - dt);
    if (ball->leaves) {
        ball->life -= dt;
        if (ball->life <= 0.0f) {
            ball->fading = true;
        }
    }
    if (ball->fading) {
        ball->formed -= dt / BALL_FADE_TIME;
        if (ball->formed <= 0.0f) {
            ball_remove(ball);
        }
    } else {
        ball->formed = fminf(1.0f, ball->formed + dt / BALL_FORM_TIME);
    }

    if (ball->kind == BALL_NOVA) {
        float gap = vec3_length(vec3_flat(vec3_sub(ball->position, game->pole.position)));
        float near = clampf(1.0f - (gap - 1.2f) / 4.0f, 0.0f, 1.0f);
        ball->heat = ball->fuse > 0.0f ? 1.0f : mixf(ball->heat, near, easing(8.0f, dt));
    } else if (ball->kind == BALL_CORE) {
        float damage = (float)ball->hits / (float)CORE_HITS;
        ball->heat = mixf(ball->heat, damage, easing(6.0f, dt));
    } else {
        // It glows for as long as nothing can touch it.
        ball->heat = fmaxf(ball->dash / BALL_DASH_TIME, ball->heat - dt / 0.35f);
    }
}

void balls_update(runtime_state *runtime, game_state *game, float dt) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        if (!ball->active) {
            continue;
        }
        age_ball(game, ball, dt);
        // While it forms, a ball hangs still, so that you can see where it
        // will come from.
        if (ball->active && !ball->hovering && (ball->formed >= 1.0f || ball->fading)) {
            move_ball(runtime, game, ball, dt);
        }
    }
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        if (!collides(&game->balls[i])) {
            continue;
        }
        for (int j = i + 1; j < GAME_BALL_COUNT; ++j) {
            if (collides(&game->balls[j])) {
                collide(runtime, &game->balls[i], &game->balls[j]);
            }
        }
    }
}

void balls_publish(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        runtime_object *object = runtime_get_object(runtime, GAME_OBJ_BALL_FIRST + (uint32_t)i);
        if (!ball->active) {
            object->teleported = object->size != 0.0f;
            object->size = 0.0f;
            continue;
        }
        // A new ball, perhaps in the slot of one that popped in this step.
        object->teleported = object->size == 0.0f || ball->fresh;
        ball->fresh = false;
        object->size = ball->radius;
        object->position = ball->position;
        object->rotation = ball->rotation;
        object->params[0] = (float)ball->kind;
        object->params[1] = ball->heat;
        object->params[2] = ball->formed;
    }
}
