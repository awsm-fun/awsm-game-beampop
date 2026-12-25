// maths.h — the small sums that several files of the game share.

#ifndef MATHS_H
#define MATHS_H

#include <math.h>
#include <stdint.h>

#include "game/game.h"
#include "runtime/math3d.h"

static constexpr float PI = 3.14159265f;
static constexpr vec3 VEC3_UP = {0.0f, 1.0f, 0.0f};
static constexpr vec3 VEC3_ZERO = {0.0f, 0.0f, 0.0f};

static inline vec3 vec3_sub(vec3 a, vec3 b) {
    return (vec3){a.x - b.x, a.y - b.y, a.z - b.z};
}

static inline float vec3_dot(vec3 a, vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// The part of `v` along the floor.
static inline vec3 vec3_flat(vec3 v) {
    return (vec3){v.x, 0.0f, v.z};
}

static inline float mixf(float a, float b, float t) {
    return a + (b - a) * t;
}

// `value` moved towards `goal` by at most `step`.
static inline float approachf(float value, float goal, float step) {
    return value < goal ? fminf(value + step, goal) : fmaxf(value - step, goal);
}

// How much of the way to go in `dt` to close in at `rate` per second,
// whatever the step rate.
static inline float easing(float rate, float dt) {
    return 1.0f - expf(-rate * dt);
}

// The same angle within -pi..pi.
static inline float wrap_angle(float angle) {
    return angle - 2.0f * PI * floorf((angle + PI) / (2.0f * PI));
}

// ── Chance ── the same from run to run, so that the tests can rely on it.

static inline float random_unit(game_state *game) { // 0 <= x < 1
    uint32_t x = game->random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    game->random = x;
    return (float)(x >> 8) / 16777216.0f;
}

static inline float random_between(game_state *game, float lo, float hi) {
    return lo + (hi - lo) * random_unit(game);
}

#endif // MATHS_H
