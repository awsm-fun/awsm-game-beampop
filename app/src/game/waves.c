// waves.c — which balls join when.

#include "game/waves.h"

#include <math.h>

#include "game/balls.h"
#include "game/maths.h"

static_assert(WAVE_ENTRIES_MAX <= 32, "game_wave.joined has one bit per entry");

// ── The five waves of docs/design.md ───────────────────────────────────────

static const game_wave CAMPAIGN[CAMPAIGN_WAVES] = {
    {.time = 60.0f, .count = 1, .entries = {{.kind = BALL_CHROME, .size = BALL_L}}},
    {.time = 75.0f,
     .count = 5,
     .entries = {{.kind = BALL_CHROME, .size = BALL_L},
                 {.kind = BALL_CHROME, .size = BALL_L},
                 {.kind = BALL_NOVA, .size = BALL_M},
                 {.at = 12.0f, .kind = BALL_VOLT, .size = BALL_M},
                 {.at = 20.0f, .kind = BALL_HEART, .size = BALL_M}}},
    {.time = 90.0f,
     .count = 7,
     .entries = {{.kind = BALL_CHROME, .size = BALL_L},
                 {.kind = BALL_CHROME, .size = BALL_L},
                 {.kind = BALL_CHROME, .size = BALL_M},
                 {.kind = BALL_CHROME, .size = BALL_M},
                 {.kind = BALL_NOVA, .size = BALL_M},
                 {.at = 10.0f, .kind = BALL_VOLT, .size = BALL_M},
                 {.at = 18.0f, .kind = BALL_HEART, .size = BALL_M}}},
    {.time = 105.0f,
     .count = 8,
     .entries = {{.kind = BALL_CHROME, .size = BALL_XL},
                 {.kind = BALL_CHROME, .size = BALL_L},
                 {.kind = BALL_CHROME, .size = BALL_M},
                 {.kind = BALL_NOVA, .size = BALL_M},
                 {.kind = BALL_NOVA, .size = BALL_M},
                 {.at = 15.0f, .kind = BALL_VOLT, .size = BALL_M},
                 {.at = 50.0f, .kind = BALL_VOLT, .size = BALL_M},
                 {.at = 20.0f, .kind = BALL_HEART, .size = BALL_M}}},
    {.time = 135.0f,
     .count = 5,
     .entries = {{.kind = BALL_CORE, .size = BALL_BOSS},
                 {.at = 15.0f, .kind = BALL_NOVA, .size = BALL_M, .every = 20.0f},
                 {.at = 25.0f, .kind = BALL_VOLT, .size = BALL_M},
                 {.at = 70.0f, .kind = BALL_VOLT, .size = BALL_M},
                 {.at = 35.0f, .kind = BALL_HEART, .size = BALL_M}}},
};

// ── Without end ────────────────────────────────────────────────────────────

static void add(game_wave *plan, wave_entry entry) {
    if (plan->count < WAVE_ENTRIES_MAX) {
        plan->entries[plan->count] = entry;
        plan->count += 1;
    }
}

// The budget counts in small balls: what a ball can split into is what it
// costs.
static void endless_plan(game_wave *plan, int number) {
    game_state dice = {.random = 0x9E3779B9u * (uint32_t)number ^ 0x5EEDu};
    int beyond = number - CAMPAIGN_WAVES;
    int budget = 14 + 2 * beyond;
    if (budget > 60) {
        budget = 60;
    }
    int at_once = 10 + beyond; // how much is there from the start
    if (at_once > 20) {
        at_once = 20;
    }
    float gap = fmaxf(6.0f, 13.0f - 0.35f * (float)beyond);
    plan->time = 45.0f + 3.5f * (float)budget;

    // Helpers first: if the plan gets full, it is not these that stay out.
    add(plan, (wave_entry){.at = 12.0f, .kind = BALL_VOLT, .size = BALL_M});
    add(plan, (wave_entry){.at = 50.0f, .kind = BALL_VOLT, .size = BALL_M});
    add(plan, (wave_entry){.at = 95.0f, .kind = BALL_VOLT, .size = BALL_M});
    add(plan, (wave_entry){.at = 30.0f, .kind = BALL_HEART, .size = BALL_M});

    int spent = 0;
    if (number % CAMPAIGN_WAVES == 0) { // the boss is back
        add(plan, (wave_entry){.kind = BALL_CORE, .size = BALL_BOSS, .required = true});
        spent += ball_slots(BALL_CORE, BALL_BOSS, 0);
    }
    float at = 0.0f;
    for (int turn = 0; spent < budget; ++turn) {
        ball_kind kind = BALL_CHROME;
        ball_size size = BALL_M;
        float roll = random_unit(&dice);
        if (turn % 3 == 1 || budget - spent < 2) {
            kind = BALL_NOVA;
        } else if (roll < 0.25f && budget - spent >= 8) {
            size = BALL_XL;
        } else if (roll < 0.75f && budget - spent >= 4) {
            size = BALL_L;
        }
        int cost = ball_slots(kind, size, 0);
        if (spent + cost > at_once) {
            at += gap;
        }
        spent += cost;
        add(plan, (wave_entry){.at = at, .kind = kind, .size = size, .required = true});
    }
}

void wave_plan(game_wave *plan, int number) {
    if (number <= CAMPAIGN_WAVES) {
        *plan = CAMPAIGN[number - 1];
    } else {
        *plan = (game_wave){0};
        endless_plan(plan, number);
    }
}

// ── While it runs ──────────────────────────────────────────────────────────

static bool has_joined(const game_wave *plan, int entry) {
    return ((plan->joined >> entry) & 1u) != 0;
}

// Returns the new ball, or nullptr if there is no room for all that it can
// split into.
static game_ball *join(runtime_state *runtime, game_state *game, const wave_entry *entry) {
    if (balls_slots(game) + ball_slots(entry->kind, entry->size, 0) > GAME_BALL_COUNT) {
        return nullptr;
    }
    int slot = ball_spawn(runtime, game, entry->kind, entry->size);
    if (slot < 0) {
        return nullptr;
    }
    game_ball *ball = &game->balls[slot];
    uint32_t bit = 1u << entry->kind;
    if ((game->kinds_seen & bit) == 0) {
        game->kinds_seen |= bit;
        float kind = (float)entry->kind;
        runtime_send_event_values(runtime, GAME_EVENT_JOINED, ball->position, &kind, 1);
    }
    return ball;
}

void wave_prepare(runtime_state *runtime, game_state *game) {
    game_wave *plan = &game->plan;
    for (int i = 0; i < plan->count; ++i) {
        if (has_joined(plan, i) || plan->entries[i].at > 0.0f) {
            continue;
        }
        game_ball *ball = join(runtime, game, &plan->entries[i]);
        if (ball != nullptr) {
            ball->hovering = true;
            plan->joined |= 1u << i;
        }
        return;
    }
}

void wave_join(runtime_state *runtime, game_state *game) {
    game_wave *plan = &game->plan;
    // Whoever is quick doesn't have to wait for the next one.
    bool nothing_to_do = balls_hazards(game) == 0;
    for (int i = 0; i < plan->count; ++i) {
        wave_entry *entry = &plan->entries[i];
        bool early = nothing_to_do && entry->required;
        if (has_joined(plan, i) || (entry->at > game->wave_clock && !early)) {
            continue;
        }
        if (entry->every > 0.0f) {
            if (balls_of_kind(game, entry->kind) == 0) {
                (void)join(runtime, game, entry);
            }
            entry->at += entry->every;
        } else if (join(runtime, game, entry) != nullptr) {
            plan->joined |= 1u << i;
            nothing_to_do = nothing_to_do && !entry->required;
        }
    }
}

bool wave_is_over(const game_state *game) {
    for (int i = 0; i < game->plan.count; ++i) {
        if (game->plan.entries[i].required && !has_joined(&game->plan, i)) {
            return false;
        }
    }
    return balls_hazards(game) == 0;
}
