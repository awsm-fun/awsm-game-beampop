// test_balls.c — how balls bounce, collide and stay in the arena.

#include "game/balls.h"
#include "game/harness.h"

static harness h;

static float floor_speed(const game_ball *ball) {
    return sqrtf(ball->velocity.x * ball->velocity.x + ball->velocity.z * ball->velocity.z);
}

static void check_inside(const game_ball *ball) {
    CHECK(fabsf(ball->position.x) <= 8.0f - ball->radius + 1e-3f);
    CHECK(fabsf(ball->position.z) <= 5.0f - ball->radius + 1e-3f);
    CHECK(ball->position.y >= ball->radius - 1e-3f);
    CHECK(ball->position.y <= 6.5f - ball->radius + 1e-3f);
}

// Nobody listens to the effects in here.
static void drop_effects(void) {
    bridge_record rec;
    while (bridge_ring_pop(bridge_get_ring(h.bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
    }
}

// Alone for three minutes, every ball still bounces exactly to the height it
// began with, which is about that of its size, at its size's speed.
static void test_energy(void) {
    harness_stage(&h);
    for (int size = BALL_S; size <= BALL_XL; ++size) {
        // One from the game itself, compared with the table in the harness.
        harness_clear(&h);
        const game_ball *table = harness_ball(&h, BALL_CHROME, (ball_size)size, (vec3){0});
        float speed = table->speed;
        float height = table->radius + table->launch * table->launch / (2.0f * GRAVITY);
        float radius = table->radius;
        harness_clear(&h);
        int slot = ball_spawn(&h.runtime, h.game, BALL_CHROME, (ball_size)size);
        const game_ball *ball = &h.game->balls[slot];
        CHECK_NEAR(ball->radius, radius, 1e-6f);
        float own = radius + ball->launch * ball->launch / (2.0f * GRAVITY);
        CHECK_NEAR(own, height, 0.7f);
        height = own;
        for (int i = 0; i < 4 * APP_STEP_HZ; ++i) {
            balls_update(&h.runtime, h.game, DT);
        }
        float highest = 0.0f;
        for (int i = 0; i < 180 * APP_STEP_HZ; ++i) {
            balls_update(&h.runtime, h.game, DT);
            highest = fmaxf(highest, ball->position.y);
            float energy = GRAVITY * ball->position.y + 0.5f * ball->velocity.y * ball->velocity.y;
            if (!check_near(energy, GRAVITY * height, 0.05)) {
                CHECK_NEAR(energy, GRAVITY * height, 0.05f);
                break;
            }
        }
        CHECK_NEAR(highest, height, 0.01f);
        CHECK_NEAR(floor_speed(ball), speed, 1e-3f);
        check_inside(ball);
        drop_effects();
    }
    harness_close(&h);
}

// A crowd for two minutes: nothing leaves, nothing sticks, nothing gets
// faster or slower. And no size gathers at the bottom or at the top: each is in
// the upper half about half of the time.
static void test_crowd(void) {
    harness_stage(&h);
    harness_clear(&h);
    enum { CROWD = 18 };
    for (int i = 0; i < CROWD; ++i) {
        ball_size size = (ball_size)(i % 4);
        vec3 at = {-6.0f + 2.4f * (float)(i % 6), 1.5f + 0.15f * (float)i,
                   -3.0f + 3.0f * (float)(i / 6)};
        game_ball *ball = harness_ball(&h, BALL_CHROME, size, at);
        // Give or take as much as the game does.
        float higher = -0.7f + 0.35f * (float)(i / 4 % 5);
        ball->launch = sqrtf(ball->launch * ball->launch + 2.0f * GRAVITY * higher);
        ball->hovering = false;
        ball->velocity.x = i % 2 != 0 ? ball->speed : -ball->speed;
    }
    static int together[CROWD][CROWD];
    int longest = 0;
    int above[4] = {0};
    int looks[4] = {0};
    for (int step = 0; step < 120 * APP_STEP_HZ; ++step) {
        balls_update(&h.runtime, h.game, DT);
        for (int i = 0; i < CROWD; ++i) {
            const game_ball *a = &h.game->balls[i];
            for (int j = i + 1; j < CROWD; ++j) {
                const game_ball *b = &h.game->balls[j];
                vec3 gap = vec3_add(a->position, vec3_scale(b->position, -1.0f));
                bool touching = vec3_length(gap) < a->radius + b->radius;
                together[i][j] = touching ? together[i][j] + 1 : 0;
                longest = together[i][j] > longest ? together[i][j] : longest;
            }
            if (step % 16 == 0) {
                check_inside(a);
                CHECK_NEAR(floor_speed(a), a->speed, 1e-2f);
                float most = 0.5f * a->launch * a->launch + GRAVITY * a->radius;
                float energy = GRAVITY * a->position.y + 0.5f * a->velocity.y * a->velocity.y;
                // Only what it began with above its height, until the floor.
                CHECK(step < 2 * APP_STEP_HZ || fabsf(energy - most) <= most * 0.01f + 0.05f);
                above[a->size] += a->position.y > 3.25f;
                looks[a->size] += 1;
            }
        }
        if (step % 60 == 0) {
            drop_effects();
        }
    }
    CHECK(longest < APP_STEP_HZ * 3 / 2);
    for (int size = BALL_S; size <= BALL_XL; ++size) {
        CHECK_NEAR((float)above[size] / (float)looks[size], 0.5f, 0.13f);
    }
    harness_close(&h);
}

static void test_two_balls_swap(void) {
    harness_stage(&h);
    harness_clear(&h);
    game_ball *a = harness_ball(&h, BALL_CHROME, BALL_M, (vec3){-1.0f, 2.0f, 3.0f});
    game_ball *b = harness_ball(&h, BALL_CHROME, BALL_M, (vec3){1.0f, 2.0f, 3.0f});
    a->hovering = false;
    b->hovering = false;
    b->velocity.x = -b->speed;
    float speed = a->speed;
    harness_forget(&h);
    harness_run(&h, 0.5f);
    CHECK(a->velocity.x < 0.0f && b->velocity.x > 0.0f);
    CHECK_NEAR(floor_speed(a), speed, 1e-3f);
    CHECK(h.fx[GAME_FX_CLASH] == 1);
    CHECK_NEAR(h.last_fx[GAME_FX_CLASH].f[1], 0.0f, 0.1f);

    // A ball that is still forming is not there yet.
    a->position = (vec3){-1.0f, 2.0f, 3.0f};
    b->position = (vec3){1.0f, 2.0f, 3.0f};
    a->velocity.x = speed;
    b->velocity.x = -speed;
    b->formed = 0.0f;
    harness_run(&h, 0.5f);
    CHECK(a->velocity.x > 0.0f);
    harness_close(&h);
}

// A new ball never forms close to the pole, wherever that is.
static void test_spawn_clearance(void) {
    harness_stage(&h);
    for (int i = 0; i < 600; ++i) {
        harness_clear(&h);
        float angle = (float)i * 0.7f;
        h.game->pole.position = (vec3){7.4f * cosf(angle), 0.0f, 4.4f * sinf(angle * 1.7f)};
        int slot = ball_spawn(&h.runtime, h.game, BALL_CHROME, (ball_size)(i % 4));
        CHECK(slot >= 0);
        const game_ball *ball = &h.game->balls[slot];
        float dx = ball->position.x - h.game->pole.position.x;
        float dz = ball->position.z - h.game->pole.position.z;
        CHECK(sqrtf(dx * dx + dz * dz) >= 3.5f);
        check_inside(ball);
        drop_effects();
    }
    harness_close(&h);
}

// What the renderer gets: a slot in use has a size, and is marked when it
// starts and when another ball takes it over.
static void test_published(void) {
    harness_open(&h);
    harness_play(&h, 1);
    uint32_t slot = 0;
    while (slot < GAME_BALL_COUNT - 1 && !h.game->balls[slot].active) {
        slot += 1;
    }
    bridge_pose pose = harness_pose(&h, slot);
    CHECK_NEAR(pose.scale, 0.88f, 1e-6f);
    CHECK(pose.flags == BRIDGE_POSE_ACTIVE);
    CHECK_NEAR(pose.params[0], (float)BALL_CHROME, 0.0f);
    CHECK_NEAR(pose.params[2], 1.0f, 0.0f);
    float turn = pose.rotation[0] * pose.rotation[0] + pose.rotation[1] * pose.rotation[1] +
                 pose.rotation[2] * pose.rotation[2] + pose.rotation[3] * pose.rotation[3];
    CHECK_NEAR(turn, 1.0f, 1e-3f);

    // Popped: a half is in the same slot in the same step.
    game_ball *ball = &h.game->balls[slot];
    ball->position = (vec3){h.game->pole.position.x, 1.0f, h.game->pole.position.z};
    ball->grace = 0.0f;
    harness_step(&h);
    pose = harness_pose(&h, slot);
    CHECK_NEAR(pose.scale, 0.58f, 1e-6f);
    CHECK(pose.flags == (BRIDGE_POSE_ACTIVE | BRIDGE_POSE_TELEPORT));
    harness_step(&h);
    CHECK(harness_pose(&h, slot).flags == BRIDGE_POSE_ACTIVE);

    harness_clear(&h);
    harness_step(&h);
    pose = harness_pose(&h, slot);
    CHECK(pose.scale == 0.0f && (pose.flags & BRIDGE_POSE_TELEPORT) != 0);
    harness_close(&h);
}

int main(void) {
    test_energy();
    test_crowd();
    test_two_balls_swap();
    test_spawn_clearance();
    test_published();
    return check_report();
}
