// balls.h — how balls form, bounce, collide and split.

#ifndef BALLS_H
#define BALLS_H

#include "game/game.h"
#include "runtime/runtime.h"

// Solid: formed, and not on its way out.
bool ball_solid(const game_ball *ball);

// Whether a ball of this kind hurts at all.
bool ball_kind_hurts(ball_kind kind);

// The soap bubbles: they drift through everything, and leave after a while.
bool ball_kind_floats(ball_kind kind);

// The most balls that can ever be in the arena at once because of this one,
// however it is popped.
int ball_slots(ball_kind kind, ball_size size, int hits);

// The same for all balls there are.
int balls_slots(const game_state *game);

// Balls that must go before the wave is over.
int balls_hazards(const game_state *game);

int balls_of_kind(const game_state *game, ball_kind kind);

// Lets a ball form well away from the pole. Returns its slot, or -1 if the
// arena is full.
int ball_spawn(runtime_state *runtime, game_state *game, ball_kind kind, ball_size size);

// Throws two balls out of `where`, up, apart, and well away from the pole.
void ball_split(game_state *game, vec3 where, float from_radius, ball_size size);

// Turns a ball around so that it moves away from `from`.
void ball_send_away(game_ball *ball, vec3 from);

// The Core, a little angrier after each hit.
void ball_speed_up(game_ball *ball);

// Lets every ball vanish that `kinds` (a bit per kind) names.
void balls_fade(game_state *game, uint32_t kinds);
static constexpr uint32_t BALLS_ALL = ~0u;

// Gone at once.
void ball_remove(game_ball *ball);

// Everything that balls do by themselves in one step.
void balls_update(runtime_state *runtime, game_state *game, float dt);

// Hands them to the runtime.
void balls_publish(runtime_state *runtime, game_state *game);

#endif // BALLS_H
