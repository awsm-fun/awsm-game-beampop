// pole.h — moving the pole and firing its carriage.

#ifndef POLE_H
#define POLE_H

#include "game/game.h"
#include "runtime/runtime.h"

// What moves the pole in this step, whoever that is: the player, or the show
// on the title.
typedef struct pole_input {
    vec3 move; // along the floor, in the world; at most 1 long
    bool held; // the trigger is down
    bool tap;  // it went down since the last step
} pole_input;

// Back to rest at the foot, where it stands.
void pole_reset(game_pole *pole);

// Reads the keys, the stick and the button.
pole_input pole_read_input(const runtime_state *runtime, const game_state *game);

// Returns true in the step in which a shot came back that popped nothing.
[[nodiscard]] bool pole_update(runtime_state *runtime, game_state *game, pole_input input,
                               float dt);

void pole_start_overdrive(runtime_state *runtime, game_state *game);

// Whether the carriage or the beam below it, or the bare pole above it,
// touches this ball.
bool pole_beam_touches(const game_state *game, const game_ball *ball);
bool pole_bare_touches(const game_state *game, const game_ball *ball);

void pole_publish(runtime_state *runtime, const game_state *game);

#endif // POLE_H
