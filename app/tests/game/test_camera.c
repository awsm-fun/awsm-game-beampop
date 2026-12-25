// test_camera.c — what the camera shows, and where things are on screen.

#include "game/camera.h"
#include "game/harness.h"

static harness h;

static void test_known_points(void) {
    // Ten metres in front of a camera that looks along -Z, half the picture
    // is 10 × tan(0.35) high.
    game_camera camera = {.position = {0.0f, 1.0f, 10.0f}, .rotation = {0.0f, 0.0f, 0.0f, 1.0f}};
    float half = 10.0f * tanf(0.35f);
    float x = 9.0f;
    float y = 9.0f;
    CHECK(camera_project(&camera, 2.0f, (vec3){0.0f, 1.0f, 0.0f}, &x, &y));
    CHECK_NEAR(x, 0.0f, 1e-6f);
    CHECK_NEAR(y, 0.0f, 1e-6f);
    CHECK(camera_project(&camera, 2.0f, (vec3){half, 1.0f + half, 0.0f}, &x, &y));
    CHECK_NEAR(x, 0.5f, 1e-5f);
    CHECK_NEAR(y, 1.0f, 1e-5f);
    CHECK(!camera_project(&camera, 2.0f, (vec3){0.0f, 1.0f, 11.0f}, &x, &y));

    // Turned a quarter to the left, it looks along -X.
    camera.rotation = quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, 1.5707963f);
    CHECK(camera_project(&camera, 1.0f, (vec3){-10.0f, 1.0f, 10.0f - half}, &x, &y));
    CHECK_NEAR(x, 1.0f, 1e-5f);
}

typedef struct bounds {
    float left, right, bottom, top;
} bounds;

static bounds arena_on_screen(void) {
    bounds b = {9.0f, -9.0f, 9.0f, -9.0f};
    for (int i = 0; i < 8; ++i) {
        vec3 corner = {(i & 1) != 0 ? 8.0f : -8.0f, (i & 2) != 0 ? 6.5f : 0.0f,
                       (i & 4) != 0 ? 5.0f : -5.0f};
        float x = 0.0f;
        float y = 0.0f;
        CHECK(camera_project(&h.game->camera, h.game->aspect, corner, &x, &y));
        b.left = fminf(b.left, x);
        b.right = fmaxf(b.right, x);
        b.bottom = fminf(b.bottom, y);
        b.top = fmaxf(b.top, y);
    }
    return b;
}

static void check_visible(bounds b) {
    CHECK(b.left > -1.0f && b.right < 1.0f && b.bottom > -1.0f && b.top < 1.0f);
}

// The whole arena is in the picture, and fills it, in any window.
static void test_fits_every_window(void) {
    static const float aspects[] = {0.46f, 0.75f, 1.0f, 1.33f, 16.0f / 9.0f, 2.4f};
    for (int i = 0; i < 6; ++i) {
        harness_open(&h);
        harness_action(&h, GAME_ACTION_ASPECT, aspects[i]);
        harness_run(&h, 1.0f);
        bounds title = arena_on_screen();
        check_visible(title);
        CHECK(title.top < 0.3f); // below the logo

        harness_play(&h, 1);
        harness_clear(&h);
        (void)harness_ball(&h, BALL_VOLT, BALL_S, (vec3){0.0f, 6.0f, 0.0f});
        // Also when it follows the pole into a corner.
        for (int corner = 0; corner < 5; ++corner) {
            vec3 pole = {(corner & 1) != 0 ? 7.4f : -7.4f, 0.0f, (corner & 2) != 0 ? 4.4f : -4.4f};
            h.game->pole.position = corner < 4 ? pole : (vec3){0.0f, 0.0f, 0.0f};
            for (int step = 0; step < 3 * APP_STEP_HZ; ++step) {
                camera_update(h.game, DT);
            }
            bounds play = arena_on_screen();
            check_visible(play);
            // With the pole in the middle it nearly touches the frame. (The
            // bridge above the glass takes the rest.)
            CHECK(corner < 4 || play.top - play.bottom > 1.60f || play.right - play.left > 1.55f);
        }
        harness_close(&h);
    }
}

// Play begins from the front left, low in a wide window and higher in a tall one.
static void test_first_view(void) {
    static constexpr float DEGREES = 180.0f / 3.1415927f;
    game_camera camera;
    camera_reset(&camera);
    camera_default_view(&camera, 16.0f / 9.0f);
    CHECK_NEAR(camera.yaw * DEGREES, -34.0f, 0.1f);
    CHECK_NEAR(camera.pitch * DEGREES, 19.0f, 0.1f);
    camera_default_view(&camera, 0.46f);
    CHECK_NEAR(camera.yaw * DEGREES, -66.0f, 0.1f);
    CHECK_NEAR(camera.pitch * DEGREES, 40.0f, 0.1f);
}

static void test_drag(void) {
    harness_stage(&h);
    harness_run(&h, 2.0f);
    float yaw = h.game->camera.yaw;
    float pitch = h.game->camera.pitch;
    harness_look(&h, 100.0f, 20.0f, 0.0f);
    harness_step(&h);
    float first = h.game->camera.yaw;
    CHECK(first < yaw && first > yaw - 0.3f); // it starts smoothly
    harness_run(&h, 1.0f);
    CHECK_NEAR(h.game->camera.yaw, yaw - 0.55f, 0.01f);
    CHECK_NEAR(h.game->camera.pitch, pitch + 0.11f, 0.01f);

    harness_action(&h, GAME_ACTION_INVERT, 1.0f);
    harness_action(&h, GAME_ACTION_SENSITIVITY, 2.0f);
    harness_look(&h, 0.0f, 10.0f, 0.0f);
    harness_run(&h, 1.0f);
    CHECK_NEAR(h.game->camera.pitch, pitch, 0.01f);

    // Never under the floor or straight from above, and zoom has its ends.
    harness_look(&h, 0.0f, 9999.0f, 99.0f);
    harness_run(&h, 1.0f);
    CHECK(h.game->camera.pitch > 0.1f);
    CHECK(h.game->camera.zoom < 1.6f);
    harness_look(&h, 0.0f, -9999.0f, -99.0f);
    harness_run(&h, 1.0f);
    CHECK(h.game->camera.pitch < 1.3f);
    CHECK(h.game->camera.zoom > 0.5f);
    harness_close(&h);
}

static void test_shake_is_an_option(void) {
    harness_stage(&h);
    harness_run(&h, 3.0f);
    harness_action(&h, GAME_ACTION_SHAKE, 0.0f);
    vec3 still = h.game->camera.position;
    camera_shake(&h.game->camera, 1.0f);
    harness_run(&h, 0.1f);
    CHECK_NEAR(h.game->camera.position.y, still.y, 1e-3f);
    harness_action(&h, GAME_ACTION_SHAKE, 1.0f);
    camera_shake(&h.game->camera, 1.0f);
    float most = 0.0f;
    for (int i = 0; i < 20; ++i) {
        harness_step(&h);
        most = fmaxf(most, fabsf(h.game->camera.position.y - still.y));
    }
    CHECK(most > 0.02f && most < 0.4f);
    harness_run(&h, 1.0f);
    CHECK_NEAR(h.game->camera.position.y, still.y, 1e-3f);
    harness_close(&h);
}

int main(void) {
    test_known_points();
    test_fits_every_window();
    test_first_view();
    test_drag();
    test_shake_is_an_option();
    return check_report();
}
