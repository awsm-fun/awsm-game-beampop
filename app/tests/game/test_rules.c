// test_rules.c — what carriage, pole, balls and blasts do to each other.

#include "game/harness.h"
#include "game/maths.h"

static harness h;

static int count_size(ball_size size) {
    int count = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        count += h.game->balls[i].active && h.game->balls[i].size == size;
    }
    return count;
}

// The carriage as if it stood still at `height`.
static void hold_carriage(float height) {
    h.game->pole.state = POLE_HELD_RISING;
    h.game->pole.carriage = height;
    h.game->button = true;
}

static void test_splitting(void) {
    static const ball_size sizes[] = {BALL_XL, BALL_L, BALL_M, BALL_S};
    for (int i = 0; i < 4; ++i) {
        harness_stage(&h);
        hold_carriage(1.4f);
        int smaller = i < 3 ? count_size(sizes[i + 1]) : 0;
        int same = count_size(sizes[i]);
        (void)harness_ball(&h, BALL_CHROME, sizes[i], (vec3){0.0f, 2.0f, 0.5f});
        harness_step(&h);
        CHECK(h.events[GAME_EVENT_POP] == 1);
        CHECK(count_size(sizes[i]) == same);
        if (i == 3) {
            CHECK(harness_balls(&h) == 1); // the one far off
        } else {
            CHECK(count_size(sizes[i + 1]) == smaller + 2);
        }
        harness_close(&h);
    }
}

static void test_halves_are_seen_apart_and_dont_hurt_at_once(void) {
    harness_stage(&h);
    hold_carriage(0.9f);
    (void)harness_ball(&h, BALL_CHROME, BALL_M, (vec3){0.0f, 1.5f, 0.5f});
    harness_step(&h);
    const game_ball *halves[2] = {&h.game->balls[1], &h.game->balls[1]};
    int found = 0;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        if (h.game->balls[i].active && h.game->balls[i].position.x < 5.0f && found < 2) {
            halves[found++] = &h.game->balls[i];
        }
    }
    CHECK(found == 2);
    float yaw = h.game->camera.look_yaw;
    float apart = (halves[0]->velocity.x - halves[1]->velocity.x) * cosf(yaw) -
                  (halves[0]->velocity.z - halves[1]->velocity.z) * sinf(yaw);
    CHECK(fabsf(apart) > halves[0]->speed); // of twice that, sideways on screen
    CHECK(halves[0]->velocity.y > 1.0f && halves[1]->velocity.y > 1.0f);
    harness_run(&h, BALL_DASH_TIME * 0.9f);
    CHECK(h.game->hearts == HEARTS_MAX);
    CHECK(h.events[GAME_EVENT_POP] == 1); // not shredded by the same touch either
    harness_close(&h);
}

// Wherever a ball is popped, its halves are out of reach of a pole that stands
// still before they count again, and stay so for a moment.
static void test_halves_get_away(void) {
    static const vec3 poles[] = {{0}, {7.3f, 0.0f, 4.3f}, {-7.3f, 0.0f, 0.0f}, {2.0f, 0.0f, -4.3f}};
    static const ball_size sizes[] = {BALL_M, BALL_L, BALL_XL};
    float nearest = 99.0f;
    for (int i = 0; i < 4 * 3 * 12; ++i) {
        harness_open(&h);
        harness_play(&h, 1);
        harness_clear(&h);
        h.game->pole.position = poles[i % 4];
        ball_size size = sizes[i / 4 % 3];
        float angle = (float)(i / 12) * 0.5236f;
        game_ball *ball = harness_ball(&h, BALL_CHROME, size, (vec3){0.0f, 2.0f, 0.0f});
        float away = ball->radius + 0.3f;
        float reach_x = 8.0f - ball->radius;
        float reach_z = 5.0f - ball->radius;
        ball->position.x = clampf(poles[i % 4].x + away * cosf(angle), -reach_x, reach_x);
        ball->position.z = clampf(poles[i % 4].z + away * sinf(angle), -reach_z, reach_z);
        hold_carriage(1.4f);
        harness_step(&h);
        CHECK(h.game->pops == 1);
        for (int step = 0; step < 170; ++step) {
            harness_step(&h);
            for (int k = 0; k < GAME_BALL_COUNT; ++k) {
                const game_ball *half = &h.game->balls[k];
                if (half->active && half->grace <= 0.0f) {
                    vec3 gap = vec3_flat(vec3_sub(half->position, h.game->pole.position));
                    nearest = fminf(nearest, vec3_length(gap) - half->radius);
                }
            }
        }
        CHECK(h.game->pops == 1 && h.game->hearts == HEARTS_MAX);
        harness_close(&h);
    }
    CHECK(nearest > 2.0f);
    if (nearest <= 2.0f) {
        fprintf(stderr, "nearest %.2f\n", (double)nearest);
    }
}

// The one rule: the carriage pops, the pole below it and above it gets hurt.
static void test_carriage_and_pole(void) {
    static const struct {
        float carriage;
        float height;
        float beside; // from the pole's axis to the ball's surface
        bool pops;
        bool hurts;
    } cases[] = {
        {3.0f, 3.6f, 0.1f, true, false},          // the carriage
        {3.0f, 3.6f, 0.6f, true, false},          // which is wider than the pole
        {3.0f, 3.6f, 0.7f, false, false},         // past it
        {3.0f, 1.0f, 0.1f, false, true},          // the pole below it
        {3.0f, 1.0f, 0.2f, false, false},         // just past the pole
        {3.0f, 5.0f, 0.1f, false, true},          // above it
        {3.0f, 4.4f, 0.1f, true, false},          // both at once: popped
        {CARRIAGE_LOW, 0.4f, 0.1f, true, false},  // rolls into the foot
        {CARRIAGE_LOW, 2.3f, 0.1f, false, true},  // over it
        {CARRIAGE_HIGH, 0.4f, 0.1f, false, true}, // the foot, with nobody there
        {CARRIAGE_HIGH, 4.9f, 0.1f, true, false}, // up there
    };
    for (int i = 0; i < 11; ++i) {
        harness_stage(&h);
        hold_carriage(cases[i].carriage);
        vec3 at = {0.0f, cases[i].height, 0.36f + cases[i].beside};
        (void)harness_ball(&h, BALL_CHROME, BALL_S, at);
        harness_step(&h);
        bool popped = h.events[GAME_EVENT_POP] == 1;
        bool hurt = h.game->hearts < HEARTS_MAX;
        if (popped != cases[i].pops || hurt != cases[i].hurts) {
            fprintf(stderr, "case %d: popped %d, hurt %d\n", i, popped, hurt);
            CHECK(false);
        }
        harness_close(&h);
    }
}

// It pops what is in its way, up and down.
static void test_passing_pops(void) {
    harness_stage(&h);
    h.game->pole.state = POLE_RISING;
    h.game->pole.carriage = CARRIAGE_LOW;
    float way = (CARRIAGE_HIGH - CARRIAGE_LOW) / CARRIAGE_SPEED;
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 2.9f, 0.7f});
    harness_run(&h, way);
    CHECK(h.events[GAME_EVENT_POP] == 1);
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 2.9f, -0.7f});
    harness_run(&h, way);
    CHECK(h.events[GAME_EVENT_POP] == 2);
    CHECK(h.game->hearts == HEARTS_MAX);
    harness_close(&h);
}

static void test_being_hurt(void) {
    harness_stage(&h);
    hold_carriage(CARRIAGE_LOW);
    h.game->combo = 5;
    game_ball *ball = harness_ball(&h, BALL_CHROME, BALL_M, (vec3){0.5f, 3.0f, 0.0f});
    ball->velocity = (vec3){-ball->speed, 0.0f, 0.0f};
    game_ball *near_by = harness_ball(&h, BALL_CHROME, BALL_M, (vec3){-3.0f, 1.0f, 0.0f});
    near_by->velocity = (vec3){near_by->speed, 0.0f, 0.0f};
    harness_step(&h);
    CHECK(h.game->hearts == 2);
    CHECK(h.game->combo == 1);
    CHECK(h.events[GAME_EVENT_COMBO_LOST] == 1);
    CHECK_NEAR(h.event[GAME_EVENT_COMBO_LOST].f[4], 5.0f, 0.0f);
    CHECK(h.game->hits_taken == 1);
    CHECK(!h.game->untouched);
    CHECK(h.events[GAME_EVENT_HURT] == 1);
    CHECK(h.fx[GAME_FX_HURT] == 1);
    CHECK(h.last_fx[GAME_FX_HURT].f[4] < -0.9f);                  // away from the ball
    CHECK(ball->velocity.x > 0.0f && near_by->velocity.x < 0.0f); // pushed away
    CHECK_NEAR(harness_pose(&h, GAME_OBJ_POLE).params[2], 1.0f, 0.02f);

    // It stays in the pole, but nothing hurts for a while.
    harness_run(&h, HURT_TIME - 0.1f);
    CHECK(h.game->hearts == 2);
    harness_run(&h, 0.3f);
    CHECK(h.game->hearts == 1);
    harness_run(&h, HURT_TIME + 0.3f);
    CHECK(h.game->phase == GAME_PHASE_OVER);
    harness_close(&h);
}

static void test_harmless(void) {
    harness_stage(&h);
    hold_carriage(CARRIAGE_LOW);
    (void)harness_ball(&h, BALL_VOLT, BALL_M, (vec3){0.3f, 3.0f, 0.0f});
    (void)harness_ball(&h, BALL_HEART, BALL_M, (vec3){-0.3f, 4.0f, 0.0f});
    game_ball *forming = harness_ball(&h, BALL_CHROME, BALL_M, (vec3){0.0f, 3.0f, 0.3f});
    forming->formed = 0.0f;
    harness_run(&h, BALL_FORM_TIME - 0.05f);
    CHECK(h.game->hearts == HEARTS_MAX);
    CHECK(h.events[GAME_EVENT_POP] == 0);
    hold_carriage(3.0f);
    forming->formed = 0.0f;
    harness_step(&h);
    CHECK(h.events[GAME_EVENT_POP] == 2); // not the one that is forming
    harness_close(&h);
}

static void test_nova(void) {
    harness_stage(&h);
    hold_carriage(1.4f);
    (void)harness_ball(&h, BALL_NOVA, BALL_M, (vec3){0.8f, 2.0f, 0.0f});
    game_ball *inside = harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.8f, 2.0f, 3.5f});
    game_ball *outside = harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.8f, 2.0f, -3.7f});
    harness_step(&h);
    CHECK(h.fx[GAME_FX_BLAST] == 1);
    CHECK_NEAR(h.last_fx[GAME_FX_BLAST].f[7], BLAST_RADIUS, 1e-6f);
    CHECK(!inside->active);
    CHECK(outside->active);
    CHECK(h.game->combo == 3);
    harness_close(&h);

    // A chain runs from Nova to Nova, each a moment after the last, and
    // reaches what the first one couldn't.
    harness_stage(&h);
    hold_carriage(1.4f);
    (void)harness_ball(&h, BALL_NOVA, BALL_M, (vec3){-0.8f, 2.0f, 0.0f});
    game_ball *second = harness_ball(&h, BALL_NOVA, BALL_M, (vec3){-4.2f, 2.0f, 0.0f});
    game_ball *last = harness_ball(&h, BALL_CHROME, BALL_S, (vec3){-7.0f, 2.0f, 0.0f});
    harness_step(&h);
    CHECK(h.fx[GAME_FX_BLAST] == 1);
    CHECK(second->active && last->active);
    harness_run(&h, BLAST_FUSE);
    CHECK(h.fx[GAME_FX_BLAST] == 1);
    harness_run(&h, 0.12f); // the first blast slowed the time down
    CHECK(h.fx[GAME_FX_BLAST] == 2);
    CHECK(!second->active && !last->active);
    harness_close(&h);
}

static void test_overdrive(void) {
    harness_stage(&h);
    hold_carriage(1.4f);
    (void)harness_ball(&h, BALL_VOLT, BALL_M, (vec3){0.8f, 2.0f, 0.0f});
    harness_step(&h);
    CHECK(h.events[GAME_EVENT_OVERDRIVE] == 1);
    harness_run(&h, 1.0f);
    // All of the pole pops now, and the carriage still goes up and down.
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 6.0f, 0.3f});
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 0.4f, 0.3f});
    harness_step(&h);
    CHECK(h.events[GAME_EVENT_POP] == 3);
    CHECK(h.game->hearts == HEARTS_MAX);
    CHECK_NEAR(harness_pose(&h, GAME_OBJ_STAGE).params[1], 0.8f, 0.03f);
    float carriage = h.game->pole.carriage;
    h.game->button = false;
    harness_run(&h, 0.3f);
    CHECK(h.game->pole.carriage > carriage);
    harness_run(&h, 3.8f);
    CHECK(h.game->pole.overdrive == 0.0f);
    // A moment to get away from what is near, then it hurts again.
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 3.0f, 0.3f});
    harness_step(&h);
    CHECK(h.events[GAME_EVENT_POP] == 3);
    CHECK(h.game->hearts == HEARTS_MAX);
    harness_clear(&h);
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){7.5f, 1.0f, 4.5f});
    harness_run(&h, OVERDRIVE_GRACE);
    CHECK(h.game->pole.hurt <= 0.0f);
    harness_close(&h);
}

static void test_heart(void) {
    harness_stage(&h);
    h.game->hearts = 1;
    (void)harness_ball(&h, BALL_HEART, BALL_M, (vec3){0.8f, 1.0f, 0.0f});
    harness_step(&h);
    CHECK(h.game->hearts == 2);
    CHECK_NEAR(h.event[GAME_EVENT_HEAL].f[5], 0.0f, 0.0f);
    h.game->hearts = HEARTS_MAX;
    int score = h.game->score;
    (void)harness_ball(&h, BALL_HEART, BALL_M, (vec3){0.8f, 1.0f, 0.0f});
    harness_step(&h);
    CHECK(h.game->hearts == HEARTS_MAX);
    CHECK_NEAR(h.event[GAME_EVENT_HEAL].f[5], (float)HEART_BONUS, 0.0f);
    CHECK(h.game->score >= score + HEART_BONUS);

    // Not caught, it leaves.
    game_ball *heart = harness_ball(&h, BALL_HEART, BALL_M, (vec3){5.0f, 2.0f, 0.0f});
    heart->leaves = true;
    heart->life = HELPER_TIME;
    harness_run(&h, HELPER_TIME - 0.1f);
    CHECK(heart->active && !heart->fading);
    harness_run(&h, 0.2f + BALL_FADE_TIME);
    CHECK(!heart->active);
    harness_close(&h);
}

// Rush and Drag change the carriage's speed for a while, and nothing else.
static void test_rush_and_drag(void) {
    static const ball_kind kinds[] = {BALL_RUSH, BALL_DRAG};
    static const float paces[] = {RUSH_PACE, DRAG_PACE};
    for (int i = 0; i < 2; ++i) {
        harness_stage(&h);
        hold_carriage(1.4f);
        // The bare pole doesn't get it, and isn't hurt by it.
        game_ball *item = harness_ball(&h, kinds[i], BALL_M, (vec3){0.0f, 5.0f, 0.3f});
        harness_step(&h);
        CHECK(item->active && h.game->hearts == HEARTS_MAX);
        item->position.y = 2.0f;
        harness_step(&h);
        CHECK(!item->active && h.game->hearts == HEARTS_MAX);
        h.game->button = false;
        float from = h.game->pole.carriage;
        harness_run(&h, 0.2f);
        CHECK_NEAR(h.game->pole.carriage - from, CARRIAGE_SPEED * paces[i] * 0.2f, 0.01f);
        CHECK_NEAR(h.event[GAME_EVENT_HUD].f[7], i == 0 ? 0.98f : -0.98f, 0.03f);
        harness_run(&h, PACE_TIME);
        CHECK(h.game->pole.pace == 1.0f);
        CHECK_NEAR(h.event[GAME_EVENT_HUD].f[7], 0.0f, 0.0f);
        harness_close(&h);
    }
}

static void test_combo_and_points(void) {
    harness_stage(&h);
    hold_carriage(CARRIAGE_LOW);
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 0.36f, 0.7f});
    harness_step(&h);
    CHECK(h.game->score == 410); // 400, and a little for the height
    CHECK(h.game->combo == 2);
    hold_carriage(CARRIAGE_HIGH);
    (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 5.0f, 0.7f});
    harness_step(&h);
    int points = 1110; // 400 × 2 × (1 + 0.5 × 5 / 6.5), in tens
    CHECK(h.game->score == 410 + points);
    CHECK_NEAR(h.event[GAME_EVENT_POP].f[6], (float)points, 0.0f);
    CHECK_NEAR(h.event[GAME_EVENT_POP].f[7], 2.0f, 0.0f);
    CHECK_NEAR(h.event[GAME_EVENT_POP].f[8], (float)BALL_CHROME, 0.0f);
    CHECK_NEAR(h.event[GAME_EVENT_POP].f[9], (float)BALL_S, 0.0f);
    hold_carriage(CARRIAGE_LOW);
    for (int i = 0; i < 12; ++i) {
        (void)harness_ball(&h, BALL_CHROME, BALL_S, (vec3){0.0f, 1.0f, 0.7f});
        harness_step(&h);
    }
    CHECK(h.game->combo == COMBO_MAX);
    harness_close(&h);
}

static void test_boss(void) {
    harness_open(&h);
    harness_play(&h, 5);
    CHECK_NEAR(h.event[GAME_EVENT_HUD].f[11], 1.0f, 0.0f);
    h.game->pole.position = (vec3){0.0f, 0.0f, 0.0f};
    harness_clear(&h);
    harness_forget(&h);
    game_ball *core = harness_ball(&h, BALL_CORE, BALL_BOSS, (vec3){0.0f, 3.0f, 1.0f});
    float speed = core->speed;
    for (int hit = 1; hit < CORE_HITS; ++hit) {
        hold_carriage(core->position.y - 0.6f);
        harness_step(&h);
        CHECK(core->active && core->kind == BALL_CORE && core->hits == hit);
        CHECK(count_size(BALL_S) == 2);
        CHECK(core->speed > speed);
        speed = core->speed;
        harness_run(&h, 0.2f); // one touch, one hit
        CHECK(core->hits == hit);
        CHECK_NEAR(h.event[GAME_EVENT_HUD].f[11], 1.0f - (float)hit / 6.0f, 1e-3f);
        // The next one, with nothing else around.
        game_ball keep = *core;
        harness_clear(&h);
        keep.armour = 0.0f;
        keep.grace = 0.0f;
        h.game->balls[0] = keep;
        core = &h.game->balls[0];
    }
    harness_forget(&h);
    hold_carriage(core->position.y - 0.6f);
    harness_step(&h);
    CHECK(h.fx[GAME_FX_BLAST] == 1);
    CHECK(harness_balls(&h) == 2 && count_size(BALL_L) == 2);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    harness_run(&h, 0.2f);
    CHECK_NEAR(h.event[GAME_EVENT_HUD].f[11], -1.0f, 0.0f);
    harness_close(&h);
}

// Big moments hold their breath.
static void test_slow_motion(void) {
    harness_stage(&h);
    hold_carriage(1.4f);
    (void)harness_ball(&h, BALL_NOVA, BALL_M, (vec3){0.8f, 2.0f, 0.0f});
    harness_step(&h);
    float clock = h.game->wave_clock;
    harness_step(&h);
    CHECK_NEAR(h.game->wave_clock - clock, 0.15f * DT, 1e-4f);
    harness_run(&h, 0.1f);
    clock = h.game->wave_clock;
    harness_step(&h);
    CHECK_NEAR(h.game->wave_clock - clock, DT, 1e-4f);
    harness_close(&h);
}

int main(void) {
    test_splitting();
    test_halves_are_seen_apart_and_dont_hurt_at_once();
    test_halves_get_away();
    test_carriage_and_pole();
    test_passing_pops();
    test_being_hurt();
    test_harmless();
    test_nova();
    test_overdrive();
    test_heart();
    test_rush_and_drag();
    test_combo_and_points();
    test_boss();
    test_slow_motion();
    return check_report();
}
