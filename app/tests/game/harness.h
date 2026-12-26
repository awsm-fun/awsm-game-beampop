// harness.h — plays the page and the renderer for the tests of the game: it
// writes the records they would write into the bridge rings, runs the
// runtime's steps, and reads back what came out.

#ifndef HARNESS_H
#define HARNESS_H

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/math3d.h"
#include "runtime/runtime.h"

static constexpr float DT = 1.0f / (float)APP_STEP_HZ;
enum { EVENT_IDS = 16, FX_IDS = 16 };

// One app with everybody it talks to. Too big for the stack, so tests keep it
// in a static.
typedef struct harness {
    bridge_header *bridge;
    runtime_state runtime;
    game_state *game; // the runtime's
    // What came out since the last harness_forget(): how often, and the last.
    int events[EVENT_IDS];
    bridge_record event[EVENT_IDS];
    int fx[FX_IDS];
    bridge_record last_fx[FX_IDS];
    int binds;
    int reloads;
} harness;

static inline void harness_push(harness *h, int ring, const bridge_record *rec) {
    CHECK(bridge_ring_push(bridge_get_ring(h->bridge, ring), rec));
}

static inline void harness_node(harness *h, const char *name, vec3 scale) {
    bridge_record rec = {.type = BRIDGE_SCENE_NODE};
    rec.u[0] = bridge_hash(name);
    rec.f[7] = 1.0f; // no rotation
    rec.f[8] = scale.x;
    rec.f[9] = scale.y;
    rec.f[10] = scale.z;
    harness_push(h, BRIDGE_RING_RENDERER_TO_APP, &rec);
}

// Describes a scene like media/live/bundle/scene.toml. `used`: an app has been
// attached to it before.
static inline void harness_send_scene(harness *h, bool used) {
    bridge_record begin = {.type = BRIDGE_SCENE_BEGIN};
    begin.u[0] = used ? 1u : 0u;
    harness_push(h, BRIDGE_RING_RENDERER_TO_APP, &begin);
    vec3 one = {1.0f, 1.0f, 1.0f};
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        char name[24];
        (void)snprintf(name, sizeof name, "Ball %02d", i);
        harness_node(h, name, one);
    }
    harness_node(h, "Pole", one);
    harness_node(h, "Stage", one);
    harness_node(h, "Camera", one);
    harness_node(h, "Arena", (vec3){16.0f, 6.5f, 10.0f});
    harness_push(h, BRIDGE_RING_RENDERER_TO_APP, &(bridge_record){.type = BRIDGE_SCENE_READY});
}

static inline void harness_forget(harness *h) {
    for (int i = 0; i < EVENT_IDS; ++i) {
        h->events[i] = 0;
    }
    for (int i = 0; i < FX_IDS; ++i) {
        h->fx[i] = 0;
    }
}

static inline void harness_step(harness *h) {
    runtime_step(&h->runtime, DT, 0);
    bridge_record rec;
    while (bridge_ring_pop(bridge_get_ring(h->bridge, BRIDGE_RING_APP_TO_DOM), &rec)) {
        if (rec.type == BRIDGE_APP_EVENT && rec.u[0] < EVENT_IDS) {
            h->events[rec.u[0]] += 1;
            h->event[rec.u[0]] = rec;
        }
    }
    while (bridge_ring_pop(bridge_get_ring(h->bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
        h->binds += rec.type == BRIDGE_CMD_BIND;
        h->reloads += rec.type == BRIDGE_CMD_RELOAD_SCENE;
        if (rec.type == BRIDGE_CMD_FX && rec.u[0] < FX_IDS) {
            h->fx[rec.u[0]] += 1;
            h->last_fx[rec.u[0]] = rec;
        }
    }
}

static inline void harness_run(harness *h, float seconds) {
    int steps = (int)lroundf(seconds * (float)APP_STEP_HZ);
    for (int i = 0; i < steps; ++i) {
        harness_step(h);
    }
}

// An app on the title. End with harness_close().
static inline void harness_open(harness *h) {
    *h = (harness){.bridge = bridge_create((float)APP_STEP_HZ)};
    runtime_init(&h->runtime, h->bridge);
    h->game = &h->runtime.game;
    harness_send_scene(h, false);
    harness_step(h);
}

static inline void harness_close(harness *h) {
    bridge_destroy(h->bridge);
    h->bridge = nullptr;
}

static inline void harness_key(harness *h, uint32_t key, bool down) {
    bridge_record rec = {.type = BRIDGE_EV_KEY};
    rec.u[0] = key;
    rec.u[1] = down ? 1u : 0u;
    harness_push(h, BRIDGE_RING_DOM_TO_APP, &rec);
}

static inline void harness_tap(harness *h, uint32_t key) {
    harness_key(h, key, true);
    harness_key(h, key, false);
}

static inline void harness_stick(harness *h, float x, float y) {
    bridge_record rec = {.type = BRIDGE_EV_STICK};
    rec.f[0] = x;
    rec.f[1] = y;
    harness_push(h, BRIDGE_RING_DOM_TO_APP, &rec);
}

static inline void harness_look(harness *h, float dx, float dy, float zoom) {
    bridge_record rec = {.type = BRIDGE_EV_LOOK};
    rec.f[0] = dx;
    rec.f[1] = dy;
    rec.f[2] = zoom;
    harness_push(h, BRIDGE_RING_DOM_TO_APP, &rec);
}

static inline void harness_action(harness *h, uint32_t action, float value) {
    bridge_record rec = {.type = BRIDGE_EV_ACTION};
    rec.u[0] = action;
    rec.f[1] = value;
    harness_push(h, BRIDGE_RING_DOM_TO_APP, &rec);
}

// The newest snapshot, read as the renderer would find it.
static inline bridge_pose harness_pose(harness *h, uint32_t slot) {
    uint32_t step = atomic_load(&h->bridge->latest_step);
    uint32_t index = step & (h->bridge->snapshot_count - 1u);
    bridge_snapshot_header *snapshot =
        (bridge_snapshot_header *)(void *)((unsigned char *)h->bridge + h->bridge->snapshot_offset +
                                           index * h->bridge->snapshot_stride);
    CHECK(snapshot->step == step);
    CHECK(atomic_load(&snapshot->version) % 2 == 0); // stable
    return bridge_snapshot_poses(snapshot)[slot];
}

// Starts at `wave` and runs until the balls drop.
static inline void harness_play(harness *h, int wave) {
    harness_action(h, GAME_ACTION_START, (float)wave);
    harness_run(h, READY_TIME + 0.05f);
    CHECK(h->game->phase == GAME_PHASE_PLAYING);
}

// ── Set pieces ── an arena with exactly the balls a test is about.

static inline void harness_clear(harness *h) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        h->game->balls[i] = (game_ball){0};
    }
}

static inline int harness_balls(const harness *h) {
    int count = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        count += h->game->balls[i].active;
    }
    return count;
}

// A ball that hangs still in the first free slot, solid and dangerous. These
// numbers are the table in docs/design.md, written down a second time on
// purpose.
static inline game_ball *harness_ball(harness *h, ball_kind kind, ball_size size, vec3 position) {
    static const float radii[] = {0.36f, 0.58f, 0.88f, 1.3f, 1.5f};
    static const float heights[] = {4.3f, 4.3f, 4.3f, 4.4f, 4.6f};
    static const float speeds[] = {3.9f, 3.3f, 2.7f, 2.2f, 1.9f};
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &h->game->balls[i];
        if (!ball->active) {
            *ball = (game_ball){
                .active = true,
                .hovering = true,
                .kind = kind,
                .size = size,
                .radius = radii[size],
                .speed = speeds[size],
                .launch = sqrtf(2.0f * GRAVITY * (heights[size] - radii[size])),
                .position = position,
                .velocity = {speeds[size], 0.0f, 0.0f},
                .rotation = {0.0f, 0.0f, 0.0f, 1.0f},
                .formed = 1.0f,
            };
            return ball;
        }
    }
    CHECK(false);
    return nullptr;
}

// Plays wave 1 without its ball: the pole in the middle, and one small ball
// far off so that the wave isn't over.
static inline void harness_stage(harness *h) {
    harness_open(h);
    harness_play(h, 1);
    harness_clear(h);
    h->game->pole.position = (vec3){0.0f, 0.0f, 0.0f};
    (void)harness_ball(h, BALL_CHROME, BALL_S, (vec3){7.5f, 1.0f, 4.5f});
    harness_forget(h);
}

#endif // HARNESS_H
