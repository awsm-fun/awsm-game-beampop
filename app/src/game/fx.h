// fx.h — tells the two other sides that something happened: the renderer shows
// it, the page plays its sound.

#ifndef FX_H
#define FX_H

#include <stdint.h>

#include "runtime/math3d.h"
#include "runtime/runtime.h"

// Plays an effect (GAME_FX_*): in the picture always, as a sound only during a
// run. The show on the title is silent.
void fx_play(runtime_state *runtime, uint32_t effect, vec3 where, vec3 direction, float size,
             uint32_t variant);

// What hums and rolls: how the pole moves, a few dozen times a second.
void fx_update(runtime_state *runtime, game_state *game, float dt);

#endif // FX_H
