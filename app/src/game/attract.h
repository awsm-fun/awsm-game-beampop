// attract.h — the title's little show: balls bounce, and the pole plays along.

#ifndef ATTRACT_H
#define ATTRACT_H

#include "game/game.h"
#include "game/pole.h"
#include "runtime/runtime.h"

void attract_begin(game_state *game);

// Brings the balls (back), and says what the pole does.
pole_input attract_update(runtime_state *runtime, game_state *game, float dt);

#endif // ATTRACT_H
