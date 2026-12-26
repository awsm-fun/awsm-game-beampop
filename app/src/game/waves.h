// waves.h — which balls join when.

#ifndef WAVES_H
#define WAVES_H

#include "game/game.h"
#include "runtime/runtime.h"

// The plan for wave `number`: from the table up to OPENING_WAVES, after that
// made up from a budget that grows. The same number and seed give the same plan.
void wave_plan(game_wave *plan, int number, uint32_t seed);

// Before the run begins: lets one more of its first balls form. They hang in
// the air until they are dropped.
void wave_prepare(runtime_state *runtime, game_state *game);

// While it runs: lets the balls join whose time has come.
void wave_join(runtime_state *runtime, game_state *game, float dt);

// Nothing left that can hurt, and nothing more to come that has to.
bool wave_is_over(const game_state *game);

#endif // WAVES_H
