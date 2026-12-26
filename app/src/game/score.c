// score.c — points, combo, and what the page is told about them.

#include "game/score.h"

#include <math.h>

#include "game/camera.h"
#include "game/maths.h"

static constexpr float HUD_INTERVAL = 0.05f;
static constexpr int POINTS_PER_SECOND_LEFT = 20;
static constexpr int UNTOUCHED_BONUS = 1000;
static constexpr int CORE_END_POINTS = 2500;

static const int POINTS[BALL_SIZE_COUNT] = {
    [BALL_S] = 400, [BALL_M] = 200, [BALL_L] = 100, [BALL_XL] = 50, [BALL_BOSS] = 250,
};

void score_reset(game_state *game) {
    game->score = 0;
    game->combo = 1;
    game->best_combo = 1;
    game->pops = 0;
    game->holds = 0;
    game->hits_taken = 0;
    game->seconds_played = 0.0f;
}

void score_pop(runtime_state *runtime, game_state *game, const game_ball *ball, bool last_hit) {
    int base = last_hit ? CORE_END_POINTS : POINTS[ball->size];
    float height = clampf(ball->position.y / game->arena.y, 0.0f, 1.0f);
    // In tens: easier to read as they fly by.
    float exact = (float)(base * game->combo) * (1.0f + 0.5f * height);
    int points = (int)lroundf(exact / 10.0f) * 10;
    game->score += points;
    game->pops += 1;

    float x = 0.0f;
    float y = 0.0f;
    (void)camera_project(&game->camera, game->aspect, ball->position, &x, &y);
    const float values[] = {
        x, y, (float)points, (float)game->combo, (float)ball->kind, (float)ball->size,
    };
    runtime_send_event_values(runtime, GAME_EVENT_POP, ball->position, values, 6);

    if (game->combo > game->best_combo) {
        game->best_combo = game->combo;
    }
    game->combo = game->combo < COMBO_MAX ? game->combo + 1 : COMBO_MAX;
}

void score_lose_combo(runtime_state *runtime, game_state *game) {
    if (game->combo > 1) {
        float lost = (float)game->combo;
        runtime_send_event_values(runtime, GAME_EVENT_COMBO_LOST, game->pole.position, &lost, 1);
    }
    game->combo = 1;
}

void score_cleared(runtime_state *runtime, game_state *game) {
    int time_bonus = POINTS_PER_SECOND_LEFT * (int)fmaxf(0.0f, game->time_left);
    int untouched_bonus = game->untouched ? UNTOUCHED_BONUS : 0;
    game->score += time_bonus + untouched_bonus;
    const float values[] = {(float)game->wave, (float)time_bonus, (float)untouched_bonus};
    runtime_send_event_values(runtime, GAME_EVENT_CLEARED, game->pole.position, values, 3);
}

void score_send_phase(runtime_state *runtime, game_state *game) {
    const float values[] = {(float)game->phase, (float)game->wave};
    runtime_send_event_values(runtime, GAME_EVENT_PHASE, game->pole.position, values, 2);
    game->hud_due = true;
}

void score_send_result(runtime_state *runtime, game_state *game) {
    const float values[] = {
        (float)game->score, (float)game->wave,       (float)game->best_combo, (float)game->pops,
        (float)game->holds, (float)game->hits_taken, game->seconds_played,
    };
    runtime_send_event_values(runtime, GAME_EVENT_RESULT, game->pole.position, values, 7);
}

static float boss_health(const game_state *game) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &game->balls[i];
        if (ball->active && !ball->fading && ball->kind == BALL_CORE) {
            return 1.0f - (float)ball->hits / (float)CORE_HITS;
        }
    }
    return -1.0f;
}

// How much of Rush (1..0) or Drag (-1..0) is left.
static float pace_left(const game_pole *pole) {
    float left = ceilf(pole->pace_left / PACE_TIME * 100.0f) / 100.0f;
    return pole->pace < 1.0f ? -left : left;
}

void score_update_hud(runtime_state *runtime, game_state *game, float dt) {
    game->hud_age += dt;
    // Coarse on purpose: a change too small to see is not worth a message.
    const float values[HUD_VALUES] = {
        (float)game->score,
        (float)game->combo,
        (float)game->wave,
        pace_left(&game->pole),
        (float)game->hearts,
        ceilf(game->time_left * 10.0f) / 10.0f,
        ceilf(game->pole.overdrive / OVERDRIVE_TIME * 100.0f) / 100.0f,
        boss_health(game),
    };
    bool changed = false;
    for (int i = 0; i < HUD_VALUES; ++i) {
        changed = changed || fabsf(values[i] - game->hud[i]) > 1e-4f;
    }
    if (!game->hud_due && (!changed || game->hud_age < HUD_INTERVAL)) {
        return;
    }
    for (int i = 0; i < HUD_VALUES; ++i) {
        game->hud[i] = values[i];
    }
    game->hud_due = false;
    game->hud_age = 0.0f;
    runtime_send_event_values(runtime, GAME_EVENT_HUD, game->pole.position, values, HUD_VALUES);
}
