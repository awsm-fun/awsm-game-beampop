// rules.h — what happens when carriage, pole, balls and blasts meet.

#ifndef RULES_H
#define RULES_H

#include "game/game.h"
#include "runtime/runtime.h"

// Pops what the carriage touches, sets off lit Novas, and hurts the pole where
// a ball touches it.
void rules_update(runtime_state *runtime, game_state *game, float dt);

// Time is up: the same as being hurt, without a ball.
void rules_time_up(runtime_state *runtime, game_state *game);

// A heart back for a finished wave, if one is missing.
void rules_give_heart(runtime_state *runtime, game_state *game);

// Runs the game at `scale` of its speed for `seconds` of real time.
void rules_slow_down(game_state *game, float scale, float seconds);

#endif // RULES_H
