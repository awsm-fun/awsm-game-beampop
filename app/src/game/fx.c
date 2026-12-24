// fx.c — effects for the eye and the ear. What each one sounds like is decided
// on the page (dom/audio/), what it looks like in the renderer's stage.

#include "game/fx.h"

#include "game/camera.h"
#include "game/game.h"

static constexpr float MOTION_INTERVAL = 1.0f / 30.0f;

// Where on screen, -1 (left) to 1: which ear hears it.
static float side_of(const game_state *game, vec3 where) {
    float x = 0.0f;
    float y = 0.0f;
    (void)camera_project(&game->camera, game->aspect, where, &x, &y);
    return clampf(x, -1.0f, 1.0f);
}

void fx_play(runtime_state *runtime, uint32_t effect, vec3 where, vec3 direction, float size,
             uint32_t variant) {
    runtime_play_fx(runtime, effect, where, direction, size, variant);

    const game_state *game = &runtime->game;
    if (game->phase == GAME_PHASE_TITLE) {
        return;
    }
    const float values[] = {
        (float)effect, side_of(game, where), size, (float)variant, direction.y,
    };
    runtime_send_event_values(runtime, GAME_EVENT_FX, where, values,
                              sizeof values / sizeof values[0]);
}

void fx_update(runtime_state *runtime, game_state *game, float dt) {
    if (game->phase == GAME_PHASE_TITLE || game->phase == GAME_PHASE_PAUSED) {
        return;
    }
    game->motion_age += dt;
    if (game->motion_age < MOTION_INTERVAL) {
        return;
    }
    game->motion_age = 0.0f;
    const game_pole *pole = &game->pole;
    const float values[] = {
        pole->carriage,
        (float)pole->state,
        vec3_length(pole->velocity) / POLE_SPEED,
        side_of(game, pole->position),
    };
    runtime_send_event_values(runtime, GAME_EVENT_MOTION, pole->position, values,
                              sizeof values / sizeof values[0]);
}
