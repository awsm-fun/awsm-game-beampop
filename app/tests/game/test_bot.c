// test_bot.c — a player made of code. It sees everything a fifth of a second
// late, judges distances badly, and moves in eight directions like a
// keyboard. If it can win, so can a person.
//
//   ctest runs a few games and checks that the waves can be won.
//   node build/wasm/test_bot.js 100    plays 100 games per wave and prints
//                                      how they went, for tuning.

#include <stdlib.h>
#include <string.h>

#include "game/harness.h"

static harness h;

typedef struct skill {
    const char *name;
    int reaction;    // steps until it notices anything
    int think_every; // steps between two decisions
    float misjudge;  // metres it may be wrong about where a ball is
    int attention;   // how many balls it can keep an eye on
} skill;

static const skill GOOD = {"good", 24, 10, 0.17f, 32};
static const skill CASUAL = {"casual", 34, 18, 0.42f, 4};

enum { MEMORY = 48 }; // steps it can be late at most

typedef struct bot {
    skill can;
    game_ball seen[MEMORY][GAME_BALL_COUNT]; // the last moments
    game_ball view[GAME_BALL_COUNT];         // what it goes by
    uint32_t dice;
    float aim[GAME_BALL_COUNT]; // how far off it judges each ball
    int release;                // the step in which it lets go of the trigger
    bool holding;
} bot;

static bot player;

static float roll(void) { // -1..1
    player.dice = player.dice * 1664525u + 1013904223u;
    return (float)(player.dice >> 8) / 8388608.0f - 1.0f;
}

// Where a ball it saw a moment ago will be, `ahead` seconds from now.
static vec3 foresee(const game_ball *ball, float ahead) {
    float t = ahead + (float)player.can.reaction * DT;
    vec3 p = {ball->position.x + ball->velocity.x * t, 0.0f,
              ball->position.z + ball->velocity.z * t};
    float reach_x = 8.0f - ball->radius;
    float reach_z = 5.0f - ball->radius;
    p.x = fabsf(p.x) > reach_x ? copysignf(2.0f * reach_x, p.x) - p.x : p.x;
    p.z = fabsf(p.z) > reach_z ? copysignf(2.0f * reach_z, p.z) - p.z : p.z;
    if (ball->kind == BALL_HEART) {
        p.y = ball->position.y;
        return p;
    }
    p.y = ball->position.y + ball->velocity.y * t - 0.5f * GRAVITY * t * t;
    if (p.y < ball->radius) { // it has bounced meanwhile
        float above = ball->position.y - ball->radius;
        float up = ball->velocity.y;
        float rest = t - (up + sqrtf(up * up + 2.0f * GRAVITY * fmaxf(above, 0.0f))) / GRAVITY;
        p.y = ball->radius + ball->launch * rest - 0.5f * GRAVITY * rest * rest;
    }
    return p;
}

static bool dangerous(const game_ball *ball) {
    return ball->kind != BALL_VOLT && ball->kind != BALL_HEART;
}

static bool visible(const game_ball *ball) {
    return ball->active && !ball->fading && ball->formed > 0.3f;
}

static float gap_to(vec3 at, vec3 pole, float radius) {
    float dx = at.x - pole.x;
    float dz = at.z - pole.z;
    return sqrtf(dx * dx + dz * dz) - radius;
}

// How good it is to move this way for a moment.
static float judge(const game_ball *balls, int target, float x, float z) {
    const game_pole *pole = &h.game->pole;
    bool safe = pole->overdrive > 0.6f || pole->hurt > 0.6f;
    float score = 0.0f;
    for (int k = 1; k <= 7; ++k) {
        float ahead = 0.1f * (float)k;
        vec3 at = {clampf(pole->position.x + x * POLE_SPEED * ahead, -7.3f, 7.3f), 0.0f,
                   clampf(pole->position.z + z * POLE_SPEED * ahead, -4.3f, 4.3f)};
        for (int i = 0; i < GAME_BALL_COUNT; ++i) {
            if (!visible(&balls[i])) {
                continue;
            }
            vec3 there = foresee(&balls[i], ahead);
            float gap = gap_to(there, at, balls[i].radius) + player.aim[i];
            // The carriage takes what comes in low.
            bool low = there.y - balls[i].radius < 1.2f + player.aim[i];
            if (dangerous(&balls[i]) && !safe) {
                float room = i == target ? 0.45f : 0.9f;
                float weight = (1.4f - ahead) * (low ? 0.25f : 1.0f);
                score -= gap < room ? weight * (6.0f + 12.0f * (room - gap)) : 0.0f;
                score -= weight * 0.6f / (0.4f + fmaxf(gap, 0.0f));
            }
            if (i == target) {
                float wish = safe || low ? 0.0f : 0.7f;
                score -= 1.1f * fabsf(gap - wish);
            }
        }
    }
    return score;
}

static int choose_target(const game_ball *balls) {
    vec3 pole = h.game->pole.position;
    int best = -1;
    float best_cost = 1e9f;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &balls[i];
        if (!visible(ball)) {
            continue;
        }
        float cost = gap_to(foresee(ball, 0.0f), pole, ball->radius);
        cost -= dangerous(ball) ? 0.0f : 3.0f;
        cost -= ball->kind == BALL_NOVA ? 1.0f : 0.0f;
        cost += ball->kind == BALL_CORE && ball->armour > 0.0f ? 4.0f : 0.0f;
        if (cost < best_cost) {
            best_cost = cost;
            best = i;
        }
    }
    return best;
}

// How high the carriage has to go for a ball that is about to touch the pole;
// 0 if none is.
static float wanted_height(const game_ball *balls) {
    const game_pole *pole = &h.game->pole;
    float highest = 0.0f;
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        const game_ball *ball = &balls[i];
        if (!visible(ball)) {
            continue;
        }
        for (float ahead = 0.08f; ahead < 0.3f; ahead += 0.07f) {
            vec3 at = {pole->position.x + pole->velocity.x * ahead * 0.7f, 0.0f,
                       pole->position.z + pole->velocity.z * ahead * 0.7f};
            vec3 there = foresee(ball, ahead);
            float top = CARRIAGE_LOW + CARRIAGE_UP_SPEED * ahead + CARRIAGE_HEIGHT;
            float gap = gap_to(there, at, ball->radius) + player.aim[i];
            bool rolls_in = there.y - ball->radius < CARRIAGE_LOW + CARRIAGE_HEIGHT - 0.4f;
            if (gap < BEAM_RADIUS && !rolls_in && there.y < top + 0.3f * ball->radius) {
                highest = fmaxf(highest, there.y);
            }
        }
    }
    return highest;
}

// What it notices: the nearest few balls, as they were a moment ago.
static void look(int step) {
    const game_ball *then = player.seen[(step - player.can.reaction) % MEMORY];
    float distance[GAME_BALL_COUNT];
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        player.view[i] = then[i];
        distance[i] = visible(&then[i])
                          ? gap_to(then[i].position, h.game->pole.position, then[i].radius)
                          : 1e9f;
    }
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        int nearer = 0;
        for (int j = 0; j < GAME_BALL_COUNT; ++j) {
            nearer += distance[j] < distance[i];
        }
        if (nearer >= player.can.attention) {
            player.view[i].active = false;
        }
    }
}

static void trigger(bool down) {
    if (player.holding != down) {
        harness_key(&h, BRIDGE_KEY_SPACE, down);
        player.holding = down;
    }
}

static void bot_step(int step) {
    if (step % (APP_STEP_HZ / 2) == 0) {
        for (int i = 0; i < GAME_BALL_COUNT; ++i) {
            player.aim[i] = player.can.misjudge * roll();
        }
    }
    if (step >= player.release) {
        trigger(false);
    }
    if (step >= player.can.reaction && step % player.can.think_every == 0) {
        look(step);
        const game_ball *balls = player.view;
        int target = choose_target(balls);
        float best = -1e9f;
        float move_x = 0.0f;
        float move_y = 0.0f;
        float c = cosf(h.game->camera.look_yaw);
        float s = sinf(h.game->camera.look_yaw);
        for (int i = 0; i < 9; ++i) {
            // The keys: eight ways on screen, or none.
            float x = i < 8 ? cosf((float)i * 0.7853982f) : 0.0f;
            float y = i < 8 ? sinf((float)i * 0.7853982f) : 0.0f;
            float score = judge(balls, target, x * c - y * s, -x * s - y * c);
            if (score > best) {
                best = score;
                move_x = x;
                move_y = y;
            }
        }
        harness_stick(&h, move_x, move_y);
        float height = wanted_height(balls);
        if (h.game->pole.state == POLE_READY && height > 0.0f) {
            trigger(true);
            float seconds = 0.05f + (height + 0.5f - CARRIAGE_LOW) / CARRIAGE_UP_SPEED;
            player.release = step + (int)(seconds * (float)APP_STEP_HZ);
        }
    }
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        player.seen[step % MEMORY][i] = h.game->balls[i];
    }
    harness_step(&h);
}

typedef struct outcome {
    bool won;
    float seconds;
    int hearts;
    int score;
} outcome;

typedef enum style {
    PLAYS,
    PLAYS_CASUALLY,
    HOLDS,        // stands in the middle with the trigger held
    HOLDS_CORNER, // the same in a corner
    MASHES,       // stands in the middle and hammers the trigger
    WAITS,        // stands there and lets them roll in
} style;

// Plays from the start of `wave` until `last` is done or the hearts are gone.
static outcome play(int wave, int last, uint32_t seed, style how) {
    harness_open(&h);
    h.game->random ^= seed * 7919u;
    memset(&player, 0, sizeof player);
    player.dice = seed * 2654435761u + 1u;
    player.can = how == PLAYS ? GOOD : CASUAL;
    harness_action(&h, GAME_ACTION_START, (float)wave);
    if (how == HOLDS || how == HOLDS_CORNER) {
        harness_action(&h, GAME_ACTION_FIRE, 1.0f);
    }
    if (how == HOLDS_CORNER) {
        harness_stick(&h, 0.2f, 1.0f);
    }
    harness_step(&h);
    int step = 0;
    while (h.game->phase != GAME_PHASE_OVER && h.game->phase != GAME_PHASE_WON &&
           !(h.game->wave == last && h.game->phase == GAME_PHASE_CLEARED)) {
        if (how == PLAYS || how == PLAYS_CASUALLY) {
            bot_step(step);
        } else {
            if (how == MASHES && step % 10 == 0) {
                harness_tap(&h, BRIDGE_KEY_SPACE);
            }
            harness_step(&h);
        }
        step += 1;
    }
    outcome result = {h.game->phase != GAME_PHASE_OVER, h.game->seconds_played, h.game->hearts,
                      h.game->score};
    harness_close(&h);
    return result;
}

static void print_row(const char *name, int runs, int wave, int last, style how) {
    int won = 0;
    int kept = 0;
    float seconds = 0.0f;
    float longest = 0.0f;
    long score = 0;
    for (int i = 0; i < runs; ++i) {
        outcome o = play(wave, last, (uint32_t)i + 1u, how);
        score += o.score;
        if (o.won) {
            won += 1;
            kept += o.hearts;
            seconds += o.seconds;
            longest = fmaxf(longest, o.seconds);
        }
    }
    float wins = won > 0 ? (float)won : 1.0f;
    printf("%-12s %2d  won %3d%%  %5.1f s (longest %5.1f)  %.2f hearts left  %ld points\n", name,
           wave, won * 100 / runs, (double)(seconds / wins), (double)longest,
           (double)((float)kept / wins), score / runs);
}

static void print_table(int runs) {
    for (int wave = 1; wave <= 10; ++wave) {
        print_row(GOOD.name, runs, wave, wave, PLAYS);
        print_row(CASUAL.name, runs, wave, wave, PLAYS_CASUALLY);
    }
    print_row("good, all", runs, 1, CAMPAIGN_WAVES, PLAYS);
    print_row("casual, all", runs, 1, CAMPAIGN_WAVES, PLAYS_CASUALLY);
    for (int wave = 1; wave <= CAMPAIGN_WAVES; ++wave) {
        print_row("holds", runs, wave, wave, HOLDS);
        print_row("in a corner", runs, wave, wave, HOLDS_CORNER);
        print_row("mashes", runs, wave, wave, MASHES);
        print_row("waits", runs, wave, wave, WAITS);
    }
}

static int wins(int wave, int runs, style how) {
    int won = 0;
    for (int i = 0; i < runs; ++i) {
        won += play(wave, wave, 100u + (uint32_t)i, how).won;
    }
    return won;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        print_table(atoi(argv[1]));
        return EXIT_SUCCESS;
    }
    CHECK(wins(1, 8, PLAYS) >= 7);
    CHECK(wins(3, 6, PLAYS) >= 3);
    CHECK(wins(5, 6, PLAYS) >= 2);
    // It takes more than to stand there.
    CHECK(wins(4, 8, HOLDS) <= 3);
    CHECK(wins(4, 8, WAITS) <= 3);
    return check_report();
}
