// score.h — points, combo, and what the page is told about them.

#ifndef SCORE_H
#define SCORE_H

#include "game/game.h"
#include "runtime/runtime.h"

// Nothing scored yet.
void score_reset(game_state *game);

// Points for popping `ball`, and the POP event. The combo grows. `last_hit`:
// this was the end of the Core.
void score_pop(runtime_state *runtime, game_state *game, const game_ball *ball, bool last_hit);

// Back to 1. Tells the page if a combo was lost.
void score_lose_combo(runtime_state *runtime, game_state *game);

// The bonus for a wave that is done before the next one comes, and the CLEARED
// event.
void score_cleared(runtime_state *runtime, game_state *game);

void score_send_phase(runtime_state *runtime, game_state *game);
void score_send_result(runtime_state *runtime, game_state *game);

// Sends the HUD's numbers when they changed, but not more often than the page
// can use them. `dt` in real seconds.
void score_update_hud(runtime_state *runtime, game_state *game, float dt);

#endif // SCORE_H
