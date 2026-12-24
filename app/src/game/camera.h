// camera.h — where we look from.

#ifndef CAMERA_H
#define CAMERA_H

#include "game/game.h"
#include "runtime/runtime.h"

void camera_reset(game_camera *camera);

// The view that play begins with, for a window of this shape.
void camera_default_view(game_camera *camera, float aspect);

// The player dragged (radians) or zoomed (notches, > 0: away).
void camera_drag(game_camera *camera, float yaw, float pitch, float zoom);

// Trembles for a moment. 1 = as much as it ever does.
void camera_shake(game_camera *camera, float amount);

// `dt` in real seconds, however slow the game runs.
void camera_update(game_state *game, float dt);

// Where on screen a point in the world is: -1..1, y up. Returns false when it
// is behind the camera.
bool camera_project(const game_camera *camera, float aspect, vec3 point, float *x, float *y);

void camera_publish(runtime_state *runtime, const game_state *game);

#endif // CAMERA_H
