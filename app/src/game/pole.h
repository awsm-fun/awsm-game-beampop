// pole.h — moving the pole, and its carriage that goes up and down.

#ifndef POLE_H
#define POLE_H

#include "game/game.h"
#include "runtime/runtime.h"

// What moves the pole in this step, whoever that is: the player, or the show
// on the title.
typedef struct pole_input {
    vec3 move; // along the floor, in the world; at most 1 long
    bool hold; // the carriage stays where it is
} pole_input;

// The carriage starts again at the foot; the pole stays where it stands.
void pole_reset(game_pole *pole);

// Reads the keys, the stick and the button.
pole_input pole_read_input(const runtime_state *runtime, const game_state *game);

// `dt`: the player's time. `world_dt`: the world's, which big moments slow down.
// The carriage goes by that one, so that it keeps step with the balls.
void pole_update(runtime_state *runtime, game_state *game, pole_input input, float dt,
                 float world_dt);

// The carriage goes at `pace` times its speed for a while (Rush and Drag).
void pole_set_pace(game_pole *pole, float pace);

void pole_start_overdrive(runtime_state *runtime, game_state *game);

// Whether the carriage touches this ball (or, in overdrive, any of the pole);
// and whether the pole does, below the carriage or above it.
bool pole_carriage_touches(const game_state *game, const game_ball *ball);
bool pole_bare_touches(const game_state *game, const game_ball *ball);

void pole_publish(runtime_state *runtime, const game_state *game);

#endif // POLE_H
