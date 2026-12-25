// test_fx.c — what the page hears of: effects and motion during a run, nothing
// on the title.

#include "game/fx.h"

#include "game/game.h"
#include "harness.h"
#include "runtime/check.h"

static harness h;

static void test_only_during_a_run(void) {
    harness_open(&h);
    harness_run(&h, 3.0f);
    CHECK(h.events[GAME_EVENT_FX] == 0);
    CHECK(h.events[GAME_EVENT_MOTION] == 0);
    harness_close(&h);
}

static void test_motion_rate(void) {
    harness_stage(&h);
    harness_forget(&h);
    harness_run(&h, 1.0f);
    CHECK(h.events[GAME_EVENT_MOTION] >= 25 && h.events[GAME_EVENT_MOTION] <= 31);
    harness_close(&h);
}

int main(void) {
    test_only_during_a_run();
    test_motion_rate();
    return check_report();
}
