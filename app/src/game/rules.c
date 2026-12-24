// rules.c — what happens when carriage, pole, balls and blasts meet.
//
// The title's show uses the same code, but there nothing counts and nobody
// gets hurt.

#include "game/rules.h"
#include "game/fx.h"

#include <math.h>

#include "game/balls.h"
#include "game/camera.h"
#include "game/maths.h"
#include "game/pole.h"
#include "game/score.h"

static bool is_show(const game_state *game) {
    return game->phase == GAME_PHASE_TITLE;
}

void rules_slow_down(game_state *game, float scale, float seconds) {
    if (seconds >= game->slow_left) {
        game->slow_left = seconds;
        game->slow_scale = scale;
    }
}

// ── Popping ────────────────────────────────────────────────────────────────

static void pop(runtime_state *runtime, game_state *game, int slot);

static void split(game_state *game, const game_ball *from, ball_size size) {
    uint32_t before = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        before |= (game->balls[i].active ? 1u : 0u) << i;
    }
    ball_split(game, from->position, from->radius, size);
    if (!is_show(game)) {
        return;
    }
    // On the title the halves leave after a while: the show brings the whole
    // ball back instead.
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        if (game->balls[i].active && ((before >> i) & 1u) == 0) {
            game->balls[i].leaves = true;
            game->balls[i].life = 5.0f;
        }
    }
}

static void blast(runtime_state *runtime, game_state *game, vec3 centre) {
    fx_play(runtime, GAME_FX_BLAST, centre, VEC3_ZERO, BLAST_RADIUS, 0);
    if (!is_show(game)) {
        camera_shake(&game->camera, 0.75f);
        rules_slow_down(game, 0.15f, 0.07f);
    }
    // Look first, pop after: the halves of what pops are not caught in the
    // same blast.
    uint32_t caught = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &game->balls[i];
        if (ball_solid(ball) && vec3_length(vec3_sub(ball->position, centre)) <= BLAST_RADIUS) {
            caught |= 1u << i;
        }
    }
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        if (((caught >> i) & 1u) == 0) {
            continue;
        }
        game_ball *ball = &game->balls[i];
        if (ball->kind != BALL_NOVA) {
            pop(runtime, game, i);
        } else if (ball->fuse <= 0.0f) {
            // Not at once, so that you see the chain run through the arena.
            ball->fuse = BLAST_FUSE;
        }
    }
}

static void heal(runtime_state *runtime, game_state *game) {
    float bonus = 0.0f;
    if (game->hearts < HEARTS_MAX) {
        game->hearts += 1;
    } else {
        game->score += HEART_BONUS;
        bonus = (float)HEART_BONUS;
    }
    const float values[] = {(float)game->hearts, bonus};
    runtime_send_event_values(runtime, GAME_EVENT_HEAL, game->pole.position, values, 2);
    fx_play(runtime, GAME_FX_HEAL, game->pole.position, VEC3_UP, 1.0f, 0);
}

void rules_give_heart(runtime_state *runtime, game_state *game) {
    if (game->hearts < HEARTS_MAX) {
        heal(runtime, game);
    }
}

static void hit_core(runtime_state *runtime, game_state *game, int slot) {
    game_ball *core = &game->balls[slot];
    if (core->armour > 0.0f) {
        return;
    }
    core->hits += 1;
    bool last = core->hits >= CORE_HITS;
    score_pop(runtime, game, core, last);
    fx_play(runtime, GAME_FX_POP, core->position, core->velocity, core->radius,
            (uint32_t)core->kind);
    camera_shake(&game->camera, last ? 1.0f : 0.65f);
    rules_slow_down(game, 0.15f, last ? 0.09f : 0.06f);
    if (last) {
        game_ball end = *core;
        ball_remove(core);
        blast(runtime, game, end.position);
        split(game, &end, BALL_L);
        return;
    }
    core->armour = CORE_ARMOUR_TIME;
    core->grace = CORE_ARMOUR_TIME;
    ball_speed_up(core);
    ball_send_away(core, game->pole.position);
    split(game, core, BALL_S);
}

static void pop(runtime_state *runtime, game_state *game, int slot) {
    game_ball ball = game->balls[slot];
    if (ball.kind == BALL_CORE) {
        hit_core(runtime, game, slot);
        return;
    }
    if (!is_show(game)) {
        score_pop(runtime, game, &ball, false);
    }
    fx_play(runtime, GAME_FX_POP, ball.position, ball.velocity, ball.radius, (uint32_t)ball.kind);
    ball_remove(&game->balls[slot]);

    switch (ball.kind) {
    case BALL_CHROME:
        if (ball.size > BALL_S) {
            split(game, &ball, ball.size - 1);
        }
        break;
    case BALL_NOVA:
        blast(runtime, game, ball.position);
        break;
    case BALL_VOLT:
        pole_start_overdrive(runtime, game);
        if (is_show(game)) {
            game->pole.overdrive = 1.5f; // or nothing is left to look at
        } else {
            float seconds = OVERDRIVE_TIME;
            runtime_send_event_values(runtime, GAME_EVENT_OVERDRIVE, ball.position, &seconds, 1);
        }
        break;
    case BALL_HEART:
        heal(runtime, game);
        break;
    default:
        break;
    }
}

// ── Being hurt ─────────────────────────────────────────────────────────────

// `why`: 0 a ball, 1 the time.
static void lose_heart(runtime_state *runtime, game_state *game, float why) {
    game->hearts -= 1;
    game->hits_taken += 1;
    game->untouched = false;
    score_lose_combo(runtime, game);
    game->pole.hurt = HURT_TIME;
    const float values[] = {(float)game->hearts, why};
    runtime_send_event_values(runtime, GAME_EVENT_HURT, game->pole.position, values, 2);
    camera_shake(&game->camera, 1.0f);
    rules_slow_down(game, 0.15f, 0.09f);
}

static void hurt(runtime_state *runtime, game_state *game, const game_ball *by) {
    vec3 pole = game->pole.position;
    vec3 away = vec3_normalize(vec3_flat(vec3_sub(pole, by->position)));
    vec3 touched = {pole.x, clampf(by->position.y, 0.0f, game->arena.y), pole.z};
    fx_play(runtime, GAME_FX_HURT, touched, away, by->radius, (uint32_t)by->kind);
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        vec3 gap = vec3_flat(vec3_sub(ball->position, pole));
        if (ball_solid(ball) && ball_kind_hurts(ball->kind) &&
            vec3_length(gap) < PUSH_RADIUS + ball->radius) {
            ball_send_away(ball, pole);
        }
    }
    lose_heart(runtime, game, 0.0f);
}

void rules_time_up(runtime_state *runtime, game_state *game) {
    vec3 middle = {game->pole.position.x, game->arena.y * 0.5f, game->pole.position.z};
    fx_play(runtime, GAME_FX_HURT, middle, VEC3_UP, 1.0f, (uint32_t)BALL_CHROME);
    lose_heart(runtime, game, 1.0f);
}

// The title: balls just bounce off the pole.
static void bounce_off_pole(const game_state *game, game_ball *ball) {
    vec3 gap = vec3_flat(vec3_sub(ball->position, game->pole.position));
    if (vec3_dot(gap, ball->velocity) < 0.0f) {
        ball_send_away(ball, game->pole.position);
    }
}

// ── The step ───────────────────────────────────────────────────────────────

void rules_update(runtime_state *runtime, game_state *game, float dt) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        if (ball_solid(ball) && ball->fuse > 0.0f) {
            ball->fuse -= dt;
            if (ball->fuse <= 0.0f) {
                pop(runtime, game, i);
            }
        }
    }
    // The carriage first: a ball that touches both is popped.
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &game->balls[i];
        if (ball_solid(ball) && ball->grace <= 0.0f && pole_carriage_touches(game, ball)) {
            pop(runtime, game, i);
        }
    }
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &game->balls[i];
        if (!ball_solid(ball) || !pole_bare_touches(game, ball)) {
            continue;
        }
        if (is_show(game)) {
            bounce_off_pole(game, ball);
        } else if (ball->grace <= 0.0f && ball_kind_hurts(ball->kind) && game->pole.hurt <= 0.0f) {
            hurt(runtime, game, ball);
        }
    }
}
