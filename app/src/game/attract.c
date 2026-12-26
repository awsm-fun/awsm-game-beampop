// attract.c — the title's little show: balls bounce, and the pole plays along.

#include "game/attract.h"

#include <math.h>

#include "game/balls.h"
#include "game/maths.h"

static constexpr float COME_BACK_TIME = 2.5f;

// The balls in the picture the title grew from.
static const struct {
    ball_kind kind;
    ball_size size;
} CAST[ATTRACT_BALLS] = {
    {BALL_CHROME, BALL_L}, {BALL_NOVA, BALL_M},   {BALL_VOLT, BALL_M},
    {BALL_CHROME, BALL_M}, {BALL_CHROME, BALL_M}, {BALL_CHROME, BALL_S},
};

void attract_begin(game_state *game) {
    for (int i = 0; i < ATTRACT_BALLS; ++i) {
        game->attract_wait[i] = 0.4f + 0.18f * (float)i;
        game->attract_slot[i] = -1;
    }
    game->attract_goal = VEC3_ZERO;
    game->attract_goal_time = 1.5f;
}

static void bring_balls(runtime_state *runtime, game_state *game, float dt) {
    for (int i = 0; i < ATTRACT_BALLS; ++i) {
        int slot = game->attract_slot[i];
        if (slot >= 0) {
            // A half that took over the slot of its popped ball `leaves`
            // (rules.c), so it isn't mistaken for the ball itself.
            const game_ball *ball = &game->balls[slot];
            if (ball->active && !ball->fading && !ball->leaves && ball->kind == CAST[i].kind) {
                continue;
            }
            game->attract_slot[i] = -1;
            game->attract_wait[i] = COME_BACK_TIME;
        }
        game->attract_wait[i] -= dt;
        int room = GAME_BALL_COUNT - balls_slots(game);
        if (game->attract_wait[i] <= 0.0f && ball_slots(CAST[i].kind, CAST[i].size, 0) <= room) {
            game->attract_slot[i] = ball_spawn(runtime, game, CAST[i].kind, CAST[i].size);
        }
    }
}

pole_input attract_update(runtime_state *runtime, game_state *game, float dt) {
    bring_balls(runtime, game, dt);

    // Stroll to a ball, and after a while to another one.
    game->attract_goal_time -= dt;
    if (game->attract_goal_time <= 0.0f) {
        game->attract_goal_time = random_between(game, 1.6f, 3.2f);
        int slot = game->attract_slot[(int)(random_unit(game) * (float)ATTRACT_BALLS)];
        if (slot >= 0) {
            game->attract_goal = vec3_scale(vec3_flat(game->balls[slot].position), 0.75f);
        }
    }
    vec3 way = vec3_sub(game->attract_goal, vec3_flat(game->pole.position));
    float pace = 0.4f * clampf(vec3_length(way) / 1.5f, 0.0f, 1.0f);

    return (pole_input){.move = vec3_scale(vec3_normalize(way), pace)};
}
