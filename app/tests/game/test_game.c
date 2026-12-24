// test_game.c — the scene, the input, the phases of a run, and what the page
// is told.

#include "game/harness.h"
#include "game/pole.h"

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
    // It is alive: balls bounce, the pole moves, fires and pops something.
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    CHECK(harness_balls(&h) >= 4);
    CHECK(h.fx[GAME_FX_FIRE] > 5);
    CHECK(h.fx[GAME_FX_POP] > 3);
    // But nothing counts, and the page hears nothing of it.
    CHECK(h.game->score == 0 && h.game->hearts == HEARTS_MAX && h.game->shots == 0);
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

// Runs until the carriage is back at the foot. Returns how high it got.
static float ride(float *seconds) {
    float highest = 0.0f;
    int steps = 0;
    do {
        harness_step(&h);
        highest = fmaxf(highest, harness_pose(&h, GAME_OBJ_POLE).params[0]);
        steps += 1;
    } while (h.game->pole.state != POLE_READY && steps < 1000);
    *seconds = (float)steps * DT;
    return highest;
}

static void test_firing(void) {
    harness_stage(&h);
    // Shorter than a step, and still a useful hop.
    harness_tap(&h, BRIDGE_KEY_SPACE);
    float seconds = 0.0f;
    float highest = ride(&seconds);
    CHECK(highest >= CARRIAGE_HOP && highest < CARRIAGE_HOP + 0.3f);
    CHECK(h.fx[GAME_FX_FIRE] == 1 && h.fx[GAME_FX_TOP] == 0);

    // Held, it goes to the top, waits a moment and comes back.
    harness_run(&h, MISS_REST_TIME);
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    highest = ride(&seconds);
    CHECK_NEAR(highest, CARRIAGE_HIGH, 1e-5f);
    float way = CARRIAGE_HIGH - CARRIAGE_LOW;
    float expected = way / CARRIAGE_UP_SPEED + CARRIAGE_TOP_TIME + way / CARRIAGE_DOWN_SPEED;
    CHECK_NEAR(seconds, expected, 0.05f);
    CHECK(h.fx[GAME_FX_FIRE] == 2 && h.fx[GAME_FX_TOP] == 1);
    // Still held: again, by itself, but after a miss it takes a while.
    harness_run(&h, MISS_REST_TIME - 0.05f);
    CHECK(h.fx[GAME_FX_FIRE] == 2);
    harness_run(&h, 0.07f);
    CHECK(h.fx[GAME_FX_FIRE] == 3);
    // Let go on the way up: it turns around at once.
    harness_run(&h, 0.06f);
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    highest = ride(&seconds);
    CHECK(highest > CARRIAGE_HOP && highest < 3.5f);

    harness_close(&h);
}

// A press acts in the very step it arrives in, wherever the carriage is.
static void test_a_press_is_instant(void) {
    harness_stage(&h);
    game_pole *pole = &h.game->pole;
    harness_forget(&h);

    // Right after a miss, when holding on would have to wait.
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_run(&h, 1.0f);
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_step(&h);
    while (pole->state != POLE_READY) {
        harness_step(&h);
    }
    CHECK(pole->rest > 0.3f);
    harness_forget(&h);
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_step(&h);
    CHECK(h.fx[GAME_FX_FIRE] == 1);
    CHECK(pole->state == POLE_CLIMBING && pole->carriage > CARRIAGE_LOW);

    // On its way down: it turns around, but gets no higher than half way.
    while (pole->state != POLE_RETURNING) {
        harness_step(&h);
    }
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    harness_step(&h);
    CHECK(h.fx[GAME_FX_FIRE] == 2);
    CHECK(pole->state == POLE_CLIMBING);
    float highest = 0.0f;
    for (int i = 0; i < 60; ++i) {
        harness_step(&h);
        highest = fmaxf(highest, pole->carriage);
    }
    CHECK(highest <= CARRIAGE_RELAUNCH + 1e-3f);
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_run(&h, 1.0f);

    // Pressed right after a miss and held: a hop now, and the rest of the way
    // as soon as it has rested.
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_step(&h);
    while (pole->state != POLE_READY) {
        harness_step(&h);
    }
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    harness_run(&h, 0.2f);
    CHECK_NEAR(pole->carriage, CARRIAGE_TIRED, 1e-3f);
    harness_run(&h, MISS_REST_TIME);
    CHECK_NEAR(pole->carriage, CARRIAGE_HIGH, 1e-3f);
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_run(&h, 1.0f);

    // Too high to turn around: it does so as soon as it is low enough.
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    while (pole->state != POLE_TOP) {
        harness_step(&h);
    }
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_step(&h);
    harness_forget(&h);
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_run(&h, 0.18f);
    CHECK(h.fx[GAME_FX_FIRE] == 1);
    harness_close(&h);
}

// A press remembered from before overdrive must not fire by itself after it.
static void test_overdrive_forgets_a_press(void) {
    harness_stage(&h);
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    harness_run(&h, 0.05f);
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_step(&h);
    CHECK(h.game->pole.state == POLE_CLIMBING && h.game->pole.again);
    pole_start_overdrive(&h.runtime, h.game);
    harness_forget(&h);
    harness_run(&h, OVERDRIVE_TIME + 1.0f);
    CHECK(h.fx[GAME_FX_FIRE] == 0);
    CHECK(h.game->pole.state == POLE_READY);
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

static void test_firing_starts_the_wave(void) {
    harness_open(&h);
    harness_action(&h, GAME_ACTION_START, 1.0f);
    harness_run(&h, READY_LEAST + 0.1f);
    CHECK(h.game->phase == GAME_PHASE_READY);
    harness_tap(&h, BRIDGE_KEY_SPACE);
    harness_run(&h, 0.05f);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    CHECK(h.game->pole.state == POLE_CLIMBING);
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
    harness_key(&h, BRIDGE_KEY_D, true);
    harness_key(&h, BRIDGE_KEY_SPACE, true);
    harness_run(&h, 2.0f);
    bridge_pose later = harness_pose(&h, 0);
    CHECK(later.position[0] == ball.position[0] && later.position[1] == ball.position[1]);
    CHECK(h.game->time_left == left);
    CHECK(h.game->pole.state == POLE_READY);
    harness_key(&h, BRIDGE_KEY_SPACE, false);
    harness_action(&h, GAME_ACTION_PAUSE, 0.0f);
    harness_run(&h, 0.5f);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    CHECK(h.game->shots == 0); // the press in the menu was no shot
    CHECK(h.game->time_left < left);

    harness_action(&h, GAME_ACTION_QUIT, 0.0f);
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    harness_tap(&h, BRIDGE_KEY_ESCAPE); // nothing to pause there
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_TITLE);
    harness_close(&h);
}

static void test_wave_cleared(void) {
    harness_open(&h);
    harness_play(&h, 1);
    CHECK_NEAR(h.game->time_left, 60.0f, 0.1f);
    CHECK(h.events[GAME_EVENT_JOINED] == 1);
    harness_clear(&h);
    h.game->time_left = 40.5f;
    int score = h.game->score;
    harness_forget(&h);
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_CLEARED);
    CHECK(h.game->score == score + 40 * 20 + 1000);
    CHECK_NEAR(h.event[GAME_EVENT_CLEARED].f[5], 800.0f, 0.0f);
    CHECK_NEAR(h.event[GAME_EVENT_CLEARED].f[6], 1000.0f, 0.0f);
    harness_run(&h, CLEARED_TIME + 0.5f);
    CHECK(h.game->phase == GAME_PHASE_READY && h.game->wave == 2);
    harness_run(&h, READY_TIME);

    // Not without a scratch: no bonus for it.
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    harness_clear(&h);
    h.game->untouched = false;
    harness_step(&h);
    CHECK_NEAR(h.event[GAME_EVENT_CLEARED].f[6], 0.0f, 0.0f);
    harness_close(&h);
}

static void test_harmless_balls_dont_hold_up_a_wave(void) {
    harness_open(&h);
    harness_play(&h, 1);
    harness_clear(&h);
    (void)harness_ball(&h, BALL_VOLT, BALL_M, (vec3){5.0f, 2.0f, 0.0f});
    (void)harness_ball(&h, BALL_HEART, BALL_M, (vec3){-5.0f, 2.0f, 0.0f});
    harness_step(&h);
    CHECK(h.game->phase == GAME_PHASE_CLEARED);
    harness_close(&h);
}

static void test_time_up(void) {
    harness_stage(&h);
    h.game->time_left = 0.01f;
    harness_run(&h, 0.1f);
    CHECK(h.game->hearts == HEARTS_MAX - 1);
    CHECK_NEAR(h.event[GAME_EVENT_HURT].f[5], 1.0f, 0.0f); // why: the time
    CHECK(h.game->time_left > EXTRA_TIME - 0.5f && h.game->time_left <= EXTRA_TIME);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);

    h.game->hearts = 1;
    h.game->time_left = 0.01f;
    harness_run(&h, 0.5f);
    CHECK(h.game->phase == GAME_PHASE_OVER);
    CHECK(h.events[GAME_EVENT_RESULT] == 1);
    CHECK_NEAR(h.event[GAME_EVENT_RESULT].f[11], 0.0f, 0.0f); // not won
    CHECK(h.fx[GAME_FX_GAME_OVER] == 1);
    harness_close(&h);
}

static void test_winning_and_going_on(void) {
    harness_open(&h);
    harness_play(&h, 5);
    harness_clear(&h);
    harness_run(&h, CLEARED_TIME + 0.5f);
    CHECK(h.game->phase == GAME_PHASE_WON);
    CHECK(h.events[GAME_EVENT_RESULT] == 1);
    CHECK_NEAR(h.event[GAME_EVENT_RESULT].f[11], 1.0f, 0.0f);
    int score = h.game->score;
    harness_action(&h, GAME_ACTION_CONTINUE, 0.0f);
    harness_run(&h, 0.2f);
    CHECK(h.game->phase == GAME_PHASE_READY && h.game->wave == 6);
    CHECK(h.game->score == score);
    CHECK_NEAR(h.event[GAME_EVENT_HUD].f[7], 0.0f, 0.0f); // without end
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
    test_firing();
    test_a_press_is_instant();
    test_overdrive_forgets_a_press();
    test_slow_motion_spares_the_pole();
    test_firing_starts_the_wave();
    test_pause();
    test_wave_cleared();
    test_harmless_balls_dont_hold_up_a_wave();
    test_time_up();
    test_winning_and_going_on();
    test_hud_is_not_a_flood();
    return check_report();
}
