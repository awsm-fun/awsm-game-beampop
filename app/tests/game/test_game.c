// test_game.c — the scene, the input, the phases of a run, and what the page
// is told.

#include "game/harness.h"

static harness h;

static void test_scene(void) {
    h = (harness){.bridge = bridge_create((float)APP_STEP_HZ)};
    runtime_init(&h.runtime, h.bridge);
    h.game = &h.runtime.game;
    // Options may come before the scene; asking to start then does nothing.
    harness_action(&h, GAME_ACTION_ASPECT, 2.0f);
    harness_action(&h, GAME_ACTION_START, 1.0f);
    harness_step(&h);
    CHECK(harness_pose(&h, GAME_OBJ_POLE).flags == 0);

    harness_send_scene(&h, false);
    harness_step(&h);
    CHECK(h.runtime.scene_ready);
    CHECK(h.binds == GAME_OBJ_COUNT - 1); // all but the arena, which is only read
    for (uint32_t i = 0; i < GAME_OBJ_COUNT; ++i) {
        CHECK(runtime_get_object(&h.runtime, i)->found); // every name matched
    }
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    CHECK_NEAR(h.game->aspect, 2.0f, 1e-6f);
    CHECK_NEAR(h.game->arena.y, 6.5f, 1e-6f);
    CHECK(h.events[GAME_EVENT_PHASE] == 1);
    CHECK(harness_pose(&h, 0).scale == 0.0f); // no ball yet

    // A scene that starts over keeps the options.
    harness_action(&h, GAME_ACTION_SHAKE, 0.25f);
    harness_play(&h, 3);
    harness_send_scene(&h, false);
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    CHECK_NEAR(h.game->aspect, 2.0f, 1e-6f);
    CHECK_NEAR(h.game->shake, 0.25f, 1e-6f);
    harness_close(&h);
}

static void test_hot_swap(void) {
    h = (harness){.bridge = bridge_create((float)APP_STEP_HZ)};
    runtime_init(&h.runtime, h.bridge);
    h.game = &h.runtime.game;
    harness_send_scene(&h, true);
    harness_step(&h);
    // It does not take the scene over; it asks for a clean one, once.
    CHECK(!h.runtime.scene_ready);
    CHECK(h.reloads == 1);
    harness_send_scene(&h, false);
    harness_step(&h);
    CHECK(h.runtime.scene_ready);
    CHECK(h.reloads == 1);
    harness_close(&h);
}

static void test_title(void) {
    harness_open(&h);
    harness_run(&h, 60.0f);
    // It is alive: balls bounce, the pole moves and pops something.
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    CHECK(harness_balls(&h) >= 4);
    CHECK(h.fx[GAME_FX_TURN] > 50);
    CHECK(h.fx[GAME_FX_POP] > 3);
    // But nothing counts, and the page hears nothing of it.
    CHECK(h.game->score == 0 && h.game->hearts == HEARTS_MAX && h.game->holds == 0);
    CHECK(h.fx[GAME_FX_HURT] == 0);
    for (int i = GAME_EVENT_POP; i < EVENT_IDS; ++i) {
        CHECK(h.events[i] == 0);
    }
    harness_close(&h);
}

static void test_moving(void) {
    harness_stage(&h);
    harness_run(&h, 2.0f); // the camera arrives
    float yaw = h.game->camera.look_yaw;
    CHECK(yaw < -0.2f); // from the front left

    // W goes away from the camera, up to 7.5 m/s after a short start.
    harness_key(&h, BRIDGE_KEY_W, true);
    harness_run(&h, 0.5f);
    vec3 at = h.game->pole.position;
    float length = sqrtf(at.x * at.x + at.z * at.z);
    CHECK_NEAR(length, POLE_SPEED * (0.5f - POLE_ACCEL_TIME * 0.5f), 0.05f);
    CHECK_NEAR(at.x / length, -sinf(yaw), 1e-3f);
    CHECK_NEAR(at.z / length, -cosf(yaw), 1e-3f);
    harness_key(&h, BRIDGE_KEY_W, false);
    harness_run(&h, 0.3f);
    CHECK_NEAR(h.game->pole.velocity.x, 0.0f, 1e-4f);

    // Two keys are no faster than one, half a stick is slower.
    harness_key(&h, BRIDGE_KEY_S, true);
    harness_key(&h, BRIDGE_KEY_LEFT, true);
    harness_run(&h, 0.3f);
    CHECK_NEAR(vec3_length(h.game->pole.velocity), POLE_SPEED, 1e-2f);
    harness_key(&h, BRIDGE_KEY_S, false);
    harness_key(&h, BRIDGE_KEY_LEFT, false);
    h.game->pole.position = (vec3){0.0f, 0.0f, 0.0f};
    harness_stick(&h, 0.5f, 0.0f);
    harness_run(&h, 0.3f);
    float slow = vec3_length(h.game->pole.velocity);
    CHECK(slow > 1.0f && slow < 0.6f * POLE_SPEED);

    // The walls hold, and the pole faces the camera.
    harness_stick(&h, 1.0f, 1.0f);
    harness_run(&h, 4.0f);
    CHECK(fabsf(h.game->pole.position.x) <= 8.0f - POLE_MARGIN + 1e-4f);
    CHECK(fabsf(h.game->pole.position.z) <= 5.0f - POLE_MARGIN + 1e-4f);
    vec3 pole = h.game->pole.position;
    vec3 eye = h.game->camera.position;
    CHECK_NEAR(h.game->pole.yaw, atan2f(eye.x - pole.x, eye.z - pole.z), 0.02f);
    harness_close(&h);
}

// It goes up and down by itself, in a steady rhythm.
static void test_carriage_never_rests(void) {
    harness_stage(&h);
    const game_pole *pole = &h.game->pole;
    float round_trip = 2.0f * (CARRIAGE_HIGH - CARRIAGE_LOW) / CARRIAGE_SPEED;
    float from = pole->carriage;
    pole_state way = pole->state;
    float low = 99.0f;
    float high = 0.0f;
    int steps = (int)lroundf(10.0f * round_trip * (float)APP_STEP_HZ);
    for (int i = 0; i < steps; ++i) {
        float before = pole->carriage;
        harness_step(&h);
        CHECK(pole->carriage != before);
        low = fminf(low, pole->carriage);
        high = fmaxf(high, pole->carriage);
    }
    CHECK(low >= CARRIAGE_LOW && low < CARRIAGE_LOW + 0.05f);
    CHECK(high <= CARRIAGE_HIGH && high > CARRIAGE_HIGH - 0.05f);
    // After ten rounds it is where it began: no time is lost at the ends.
    CHECK(pole->state == way);
    CHECK_NEAR(pole->carriage, from, 0.05f);
    CHECK(h.fx[GAME_FX_TURN] == 20);
    harness_close(&h);
}

static void test_holding(void) {
    harness_stage(&h);
    const game_pole *pole = &h.game->pole;
    h.game->pole.state = POLE_RISING;
    h.game->pole.carriage = 2.0f;
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    harness_step(&h);
    CHECK(pole->state == POLE_HELD_RISING && pole->carriage == 2.0f);
    CHECK(h.fx[GAME_FX_HOLD] == 1 && h.last_fx[GAME_FX_HOLD].u[8] == 1);
    harness_run(&h, 3.0f);
    CHECK(pole->carriage == 2.0f);
    // Let go, it travels on the way it was going.
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_step(&h);
    CHECK(pole->state == POLE_RISING && pole->carriage > 2.0f);
    CHECK(h.fx[GAME_FX_HOLD] == 2 && h.last_fx[GAME_FX_HOLD].u[8] == 0);

    // The button does the same, also on the way down.
    h.game->pole.state = POLE_FALLING;
    h.game->pole.carriage = 3.0f;
    harness_action(&h, GAME_ACTION_HOLD, 1.0f);
    harness_run(&h, 1.0f);
    CHECK(pole->state == POLE_HELD_FALLING && pole->carriage == 3.0f);
    harness_action(&h, GAME_ACTION_HOLD, 0.0f);
    harness_step(&h);
    CHECK(pole->state == POLE_FALLING && pole->carriage < 3.0f);
    CHECK(h.game->holds == 2);
    harness_close(&h);
}

// What used to win: hammering the key only makes it slower now.
static void test_hammering_gains_nothing(void) {
    harness_stage(&h);
    for (int i = 0; i < 40; ++i) {
        float before = h.game->pole.carriage;
        harness_key(&h, BRIDGE_KEY_SPACE, i % 2 == 0);
        harness_run(&h, 0.05f);
        CHECK(fabsf(h.game->pole.carriage - before) <= CARRIAGE_SPEED * 0.05f + 1e-3f);
    }
    harness_close(&h);
}

// Slow motion is for the world, never for the player.
static void test_slow_motion_spares_the_pole(void) {
    harness_stage(&h);
    h.game->slow_left = 1.0f;
    h.game->slow_scale = 0.1f;
    float from = h.game->pole.position.x;
    float from_z = h.game->pole.position.z;
    harness_stick(&h, 1.0f, 0.0f);
    harness_run(&h, 0.2f);
    float way = hypotf(h.game->pole.position.x - from, h.game->pole.position.z - from_z);
    CHECK(way > 0.8f * 0.2f * POLE_SPEED);
    harness_close(&h);
}

static void test_a_press_starts_the_wave(void) {
    harness_open(&h);
    harness_action(&h, GAME_ACTION_START, 1.0f);
    harness_run(&h, READY_LEAST + 0.1f);
    CHECK(h.game->phase == GAME_PHASE_READY);
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_run(&h, 0.05f);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    harness_close(&h);
}

static void test_pause(void) {
    harness_open(&h);
    harness_play(&h, 3);
    harness_run(&h, 1.0f);
    harness_forget(&h);
    harness_tap(&h, BRIDGE_KEY_ESCAPE);
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_PAUSED);
    CHECK_NEAR(h.event[GAME_EVENT_PHASE].f[4], (float)GAME_PHASE_PAUSED, 0.0f);
    bridge_pose ball = harness_pose(&h, 0);
    float left = h.game->time_left;
    float carriage = h.game->pole.carriage;
    harness_key(&h, BRIDGE_KEY_D, true);
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    harness_run(&h, 2.0f);
    bridge_pose later = harness_pose(&h, 0);
    CHECK(later.position[0] == ball.position[0] && later.position[1] == ball.position[1]);
    CHECK(h.game->time_left == left);
    CHECK(h.game->pole.carriage == carriage);
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_action(&h, GAME_ACTION_PAUSE, 0.0f);
    harness_run(&h, 0.5f);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    CHECK(h.game->holds == 0); // the press in the menu was not for the pole
    CHECK(h.game->time_left < left);

    harness_action(&h, GAME_ACTION_QUIT, 0.0f);
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    harness_tap(&h, BRIDGE_KEY_ESCAPE); // nothing to pause there
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    harness_close(&h);
}

// A wave that is done early pays, and the next one follows without a stop.
static void test_wave_cleared(void) {
    harness_open(&h);
    harness_play(&h, 1);
    CHECK_NEAR(h.game->time_left, 60.0f, 0.1f);
    CHECK(h.events[GAME_EVENT_JOINED] == 1);
    harness_clear(&h);
    h.game->time_left = 40.5f;
    h.game->hearts = 1;
    int score = h.game->score;
    harness_forget(&h);
    harness_step(&h);
    CHECK(h.events[GAME_EVENT_CLEARED] == 1);
    CHECK(h.game->score == score + 40 * 20 + 1000);
    CHECK_NEAR(h.event[GAME_EVENT_CLEARED].f[5], 800.0f, 0.0f);
    CHECK_NEAR(h.event[GAME_EVENT_CLEARED].f[6], 1000.0f, 0.0f);
    CHECK(h.game->hearts == 2); // and a heart comes back
    float carriage = h.game->pole.carriage;
    harness_step(&h);
    CHECK(h.game->pole.carriage != carriage);
    harness_run(&h, WAVE_REST + 1.5f); // the big moment slowed the time down
    CHECK(h.game->phase == GAME_PHASE_PLAYING && h.game->wave == 2);
    CHECK(h.events[GAME_EVENT_PHASE] == 0);
    CHECK(h.fx[GAME_FX_WAVE_START] == 1);
    CHECK(harness_balls(&h) == 3);

    // Not without a scratch: no bonus for it.
    harness_clear(&h);
    h.game->untouched = false;
    harness_step(&h);
    CHECK_NEAR(h.event[GAME_EVENT_CLEARED].f[6], 0.0f, 0.0f);
    harness_close(&h);
}

// Good ones don't hold up a wave, and they stay for the next.
static void test_harmless_balls_dont_hold_up_a_wave(void) {
    harness_open(&h);
    harness_play(&h, 1);
    harness_clear(&h);
    (void)harness_ball(&h, BALL_VOLT, BALL_M, (vec3){5.0f, 2.0f, 0.0f});
    harness_step(&h);
    CHECK(h.events[GAME_EVENT_CLEARED] == 1);
    harness_run(&h, WAVE_REST + 1.0f);
    CHECK(h.game->wave == 2);
    CHECK(h.game->balls[0].active && h.game->balls[0].kind == BALL_VOLT);
    harness_close(&h);
}

// Too slow: the next wave comes on top of this one.
static void test_time_up(void) {
    harness_stage(&h);
    h.game->time_left = 0.01f;
    harness_run(&h, 1.0f);
    CHECK(h.game->phase == GAME_PHASE_PLAYING && h.game->wave == 2);
    CHECK(h.game->hearts == HEARTS_MAX);
    CHECK(h.events[GAME_EVENT_CLEARED] == 0);
    CHECK(harness_balls(&h) == 4); // what was left, and three more
    CHECK_NEAR(h.game->time_left, 74.0f, 0.1f);
    harness_close(&h);
}

// The boss is no finish line, and neither is anything after it.
static void test_it_never_ends(void) {
    harness_open(&h);
    harness_play(&h, 1);
    harness_forget(&h);
    for (int wave = 1; wave < 60; ++wave) {
        CHECK(h.game->wave == wave && h.game->phase == GAME_PHASE_PLAYING);
        harness_clear(&h);
        h.game->plan.count = 0;
        harness_run(&h, WAVE_REST + 0.4f);
    }
    CHECK(h.events[GAME_EVENT_PHASE] == 0 && h.events[GAME_EVENT_RESULT] == 0);
    // Only the last heart ends it.
    h.game->hearts = 0;
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_OVER);
    CHECK(h.events[GAME_EVENT_RESULT] == 1);
    CHECK_NEAR(h.event[GAME_EVENT_RESULT].f[5], 60.0f, 0.0f);
    CHECK(h.fx[GAME_FX_GAME_OVER] == 1);
    harness_close(&h);
}

static void test_hud_is_not_a_flood(void) {
    harness_open(&h);
    harness_play(&h, 3);
    harness_forget(&h);
    harness_run(&h, 5.0f);
    CHECK(h.events[GAME_EVENT_HUD] >= 45 && h.events[GAME_EVENT_HUD] <= 100);
    CHECK_NEAR(h.event[GAME_EVENT_HUD].f[11], -1.0f, 0.0f); // no boss
    harness_close(&h);
}

int main(void) {
    test_scene();
    test_hot_swap();
    test_title();
    test_moving();
    test_carriage_never_rests();
    test_holding();
    test_hammering_gains_nothing();
    test_slow_motion_spares_the_pole();
    test_a_press_starts_the_wave();
    test_pause();
    test_wave_cleared();
    test_harmless_balls_dont_hold_up_a_wave();
    test_time_up();
    test_it_never_ends();
    test_hud_is_not_a_flood();
    return check_report();
}
