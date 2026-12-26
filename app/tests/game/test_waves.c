// test_waves.c — which balls join when, and that there is always room for all
// they can split into.

#include "game/balls.h"
#include "game/harness.h"
#include "game/waves.h"

static harness h;

static void test_opening(void) {
    static const float times[] = {60.0f, 75.0f, 90.0f, 105.0f, 135.0f};
    static const int chrome[] = {1, 2, 4, 3, 0};
    static const int novas[] = {0, 1, 1, 2, 0};
    for (int wave = 1; wave <= OPENING_WAVES; ++wave) {
        harness_open(&h);
        harness_play(&h, wave);
        CHECK_NEAR(h.game->time_left, times[wave - 1], 0.1f);
        CHECK(balls_of_kind(h.game, BALL_CHROME) == chrome[wave - 1]);
        CHECK(balls_of_kind(h.game, BALL_NOVA) == novas[wave - 1]);
        CHECK(balls_of_kind(h.game, BALL_CORE) == (wave == 5 ? 1 : 0));
        CHECK(balls_of_kind(h.game, BALL_VOLT) == 0);
        CHECK_NEAR(harness_pose(&h, GAME_OBJ_STAGE).params[2], (float)(wave - 1), 0.0f);
        h.game->wave_clock = 16.0f;
        harness_run(&h, 1.0f); // they join one by one
        CHECK(balls_of_kind(h.game, BALL_VOLT) == (wave >= 2 ? 1 : 0));
        CHECK(balls_of_kind(h.game, BALL_NOVA) == (wave == 5 ? 1 : novas[wave - 1]));
        h.game->wave_clock = 46.0f;
        harness_run(&h, 1.0f);
        CHECK(balls_of_kind(h.game, BALL_HEART) == (wave >= 2 ? 1 : 0));
        // At most one Nova more at a time against the boss.
        CHECK(balls_of_kind(h.game, BALL_NOVA) == (wave == 5 ? 1 : novas[wave - 1]));
        harness_close(&h);
    }
}

static bool same_plan(const game_wave *a, const game_wave *b) {
    bool same = a->count == b->count;
    for (int i = 0; same && i < a->count; ++i) {
        same = a->entries[i].at == b->entries[i].at && a->entries[i].kind == b->entries[i].kind &&
               a->entries[i].size == b->entries[i].size;
    }
    return same;
}

// The seed is the run's: another run has other waves.
static void test_plans(void) {
    game_wave a;
    game_wave b;
    wave_plan(&a, 9, 1u);
    wave_plan(&b, 9, 1u);
    CHECK(same_plan(&a, &b));
    wave_plan(&b, 9, 2u);
    CHECK(!same_plan(&a, &b));
}

// Popping in the worst order there is for the slots: always the biggest.
static void pop_biggest(void) {
    game_ball *biggest = nullptr;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        game_ball *ball = &h.game->balls[i];
        if (ball->active && !ball->fading && ball->formed >= 1.0f && ball->armour <= 0.0f &&
            (biggest == nullptr || ball->radius > biggest->radius)) {
            biggest = ball;
        }
    }
    if (biggest != nullptr) {
        biggest->position = h.game->pole.position;
        biggest->position.y = biggest->radius;
        biggest->grace = 0.0f;
    }
}

// Waves 6 to 40: no ball is ever left out for want of a slot, and each wave
// can be cleared.
static void test_endless(void) {
    harness_open(&h);
    int budget_before = 0;
    for (int wave = 6; wave <= 40; ++wave) {
        game_wave plan;
        wave_plan(&plan, wave, (uint32_t)wave * 77u);
        int budget = 0;
        for (int i = 0; i < plan.count; ++i) {
            const wave_entry *entry = &plan.entries[i];
            budget += entry->required ? ball_slots(entry->kind, entry->size, 0) : 0;
        }
        CHECK(plan.count < WAVE_ENTRIES_MAX); // else something was left out
        CHECK(budget >= budget_before);       // never easier than the last
        budget_before = budget;

        harness_play(&h, wave);
        harness_forget(&h);
        int most = 0;
        int steps = 0;
        while (h.events[GAME_EVENT_CLEARED] == 0 && steps < 400 * APP_STEP_HZ) {
            h.game->hearts = 1000;
            h.game->time_left = 99.0f;
            // First let them pile up, then pop them faster than anyone can.
            if (h.game->wave_clock > 30.0f && steps % 12 == 0) {
                pop_biggest();
            }
            h.game->wave_clock += 3.0f * DT;
            int before = harness_balls(&h);
            int pops = h.game->pops;
            harness_step(&h);
            CHECK(harness_balls(&h) >= before - (h.game->pops - pops) - 2);
            int slots = balls_slots(h.game);
            most = slots > most ? slots : most;
            steps += 1;
        }
        CHECK(h.events[GAME_EVENT_CLEARED] == 1);
        CHECK(most <= GAME_BALL_COUNT);
    }
    harness_close(&h);
}

// Whoever pops everything early gets the next balls at once.
static void test_no_waiting(void) {
    harness_open(&h);
    harness_play(&h, 8);
    harness_clear(&h);
    harness_run(&h, 0.1f);
    CHECK(h.game->phase == GAME_PHASE_PLAYING);
    CHECK(balls_hazards(h.game) > 0);
    harness_close(&h);
}

int main(void) {
    test_opening();
    test_plans();
    test_endless();
    test_no_waiting();
    return check_report();
}
