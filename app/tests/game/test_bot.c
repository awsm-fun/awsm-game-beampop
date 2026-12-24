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

// What it can do: go one way, and send the carriage now, a little later, or not.
enum { SAMPLES = 22, PRESSES = 5 };
static constexpr float SAMPLE = 1.0f / 30.0f;
static const float PRESS_AT[PRESSES] = {99.0f, 0.0f, 0.1f, 0.2f, 0.32f};

static vec3 course[GAME_BALL_COUNT][SAMPLES];

static void foresee_all(const game_ball *balls) {
    for (int i = 0; i < GAME_BALL_COUNT; ++i) {
        for (int k = 0; k < SAMPLES && visible(&balls[i]); ++k) {
            course[i][k] = foresee(&balls[i], SAMPLE * (float)(k + 1));
        }
    }
}

static bool on_carriage(vec3 ball, float radius, float gap, float carriage) {
    float beside = fmaxf(0.0f, gap - 0.6f);
    float above = ball.y - clampf(ball.y, carriage, carriage + CARRIAGE_HEIGHT);
    return sqrtf(beside * beside + above * above) < radius;
}

// Plays it through for a moment: how well does it end?
static float judge(const game_ball *balls, int target, float x, float z, float press) {
    const game_pole *pole = &h.game->pole;
    bool up = pole->state == POLE_RISING || pole->state == POLE_HIGH;
    float carriage = pole->carriage;
    uint32_t done = 0;
    float score = press < 1.0f ? -0.15f : 0.0f;
    for (int k = 0; k < SAMPLES; ++k) {
        float ahead = SAMPLE * (float)(k + 1);
        if (press < ahead && press >= ahead - SAMPLE) {
            up = !up;
        }
        carriage = clampf(carriage + (up ? 1.0f : -1.0f) * CARRIAGE_SPEED * SAMPLE, CARRIAGE_LOW,
                          CARRIAGE_HIGH);
        vec3 at = {clampf(pole->position.x + x * POLE_SPEED * ahead, -7.3f, 7.3f), 0.0f,
                   clampf(pole->position.z + z * POLE_SPEED * ahead, -4.3f, 4.3f)};
        bool over = pole->overdrive > ahead;
        bool safe = over || pole->hurt > ahead;
        for (int i = 0; i < GAME_BALL_COUNT; ++i) {
            if (!visible(&balls[i]) || ((done >> i) & 1u) != 0) {
                continue;
            }
            float radius = balls[i].radius;
            float gap = gap_to(course[i][k], at, 0.0f) + player.aim[i];
            bool armoured = balls[i].kind == BALL_CORE && balls[i].armour > ahead;
            if (!armoured && (on_carriage(course[i][k], radius, gap, carriage) ||
                              (over && gap < radius + 0.4f))) {
                done |= 1u << i;
                score += (i == target ? 5.0f : 4.0f) * (1.3f - ahead);
            } else if (dangerous(&balls[i]) && !safe && !armoured) {
                if (gap < radius + 0.2f) {
                    done |= 1u << i;
                    score -= 45.0f * (1.4f - ahead);
                } else {
                    score -= 0.2f / (0.15f + gap - radius);
                }
            }
            if (i == target && k == SAMPLES - 1) {
                score -= 0.5f * fabsf(gap - radius - 0.6f);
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

static void bot_step(int step) {
    if (step % (APP_STEP_HZ / 2) == 0) {
        for (int i = 0; i < GAME_BALL_COUNT; ++i) {
            player.aim[i] = player.can.misjudge * roll();
        }
    }
    if (step >= player.can.reaction && step % player.can.think_every == 0) {
        look(step);
        const game_ball *balls = player.view;
        int target = choose_target(balls);
        foresee_all(balls);
        float best = -1e9f;
        float move_x = 0.0f;
        float move_y = 0.0f;
        bool press = false;
        float c = cosf(h.game->camera.look_yaw);
        float s = sinf(h.game->camera.look_yaw);
        for (int i = 0; i < 9 * PRESSES; ++i) {
            // The keys: eight ways on screen, or none.
            int way = i / PRESSES;
            float x = way < 8 ? cosf((float)way * 0.7853982f) : 0.0f;
            float y = way < 8 ? sinf((float)way * 0.7853982f) : 0.0f;
            float at = PRESS_AT[i % PRESSES];
            float score = judge(balls, target, x * c - y * s, -x * s - y * c, at);
            if (score > best) {
                best = score;
                move_x = x;
                move_y = y;
                press = at <= 0.0f;
            }
        }
        harness_stick(&h, move_x, move_y);
        if (press) {
            harness_tap(&h, BRIDGE_KEY_SPACE);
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
    MASHES, // stands in the middle and hammers the trigger
    WAITS,  // stands there and lets them roll in
} style;

// Plays from the start of `wave` until `last` is done or the hearts are gone.
static outcome play(int wave, int last, uint32_t seed, style how) {
    harness_open(&h);
    h.game->random ^= seed * 7919u;
    memset(&player, 0, sizeof player);
    player.dice = seed * 2654435761u + 1u;
    player.can = how == PLAYS ? GOOD : CASUAL;
    harness_action(&h, GAME_ACTION_START, (float)wave);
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
    print_row("mashes, all", runs, 1, CAMPAIGN_WAVES, MASHES);
    for (int wave = 1; wave <= CAMPAIGN_WAVES; ++wave) {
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
    int hammered = 0;
    for (uint32_t i = 0; i < 6; ++i) {
        hammered += play(1, CAMPAIGN_WAVES, 100u + i, MASHES).won;
    }
    CHECK(hammered <= 1);
    CHECK(wins(4, 8, WAITS) <= 3);
    return check_report();
}
