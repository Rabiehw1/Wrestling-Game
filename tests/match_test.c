#include "match.h"
#include "opponent.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static Match nearby(FighterModel first, FighterModel second)
{
    Match match;
    match_start(&match, (MatchConfig){.lineup = {first, second}, .rules = &singles_rules});
    match.wrestler[0].x = -.43f;
    match.wrestler[1].x = .43f;
    return match;
}

static unsigned step(Match *match, int player, Input action)
{
    Input inputs[FIGHTERS] = {0};
    inputs[player] = action;
    return match_update(match, inputs);
}

static unsigned wait(Match *match, int ticks)
{
    unsigned events = 0;
    while (ticks-- > 0) events |= step(match, 0, (Input){0});
    return events;
}

static void open_clinch(Match *match, int player, GrappleTier tier)
{
    Wrestler *w = &match->wrestler[player];
    step(match, player, (Input){.grapple = true, .grapple_held = true});
    assert(w->charge == 1 && w->move == NO_MOVE);
    MoveId entry = QUICK_TIE_UP;
    if (tier == STRONG_GRAPPLE) {
        const int threshold = match_hold_ticks(w);
        for (int i = 1; i < threshold - 1; ++i)
            step(match, player, (Input){.grapple_held = true});
        assert(w->charge == threshold - 1 && w->move == NO_MOVE);
        step(match, player, (Input){.grapple_held = true});
        entry = STRONG_TIE_UP;
    } else {
        step(match, player, (Input){.grapple_released = true});
    }
    assert(w->move == entry && w->age == 0);
    wait(match, moves[entry].timing.contact - 1);
    assert(match->clinch.owner < 0);
    wait(match, 1);
    assert(match->clinch.owner == player && match->clinch.tier == tier);
}

static void grapples_and_wear(void)
{
    static const GrappleTarget targets[] = {GRAPPLE_BODY, GRAPPLE_ARM, GRAPPLE_LEG};
    for (int player = 0; player < FIGHTERS; ++player) {
        for (int tier = 0; tier < GRAPPLE_TIERS; ++tier) {
            for (int i = 0; i < GRAPPLE_TARGETS; ++i) {
                Match match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
                const GrappleTarget target = targets[i];
                open_clinch(&match, player, tier);
                const Wrestler *w = &match.wrestler[player], *other = &match.wrestler[1-player];
                const MoveId id = wrestler_styles[match.config.lineup[player]].grapples->by_tier[tier][target];
                const Move *move = &moves[id];
                step(&match, player, (Input){.strike = true, .x = target == GRAPPLE_ARM ? -1 : 0,
                                             .z = target == GRAPPLE_LEG ? 1 : 0});
                assert(w->move == id && other->wear[move->effect.target] == 0);
                wait(&match, move->timing.contact - 1);
                assert(other->wear[move->effect.target] == 0);
                assert(wait(&match, 1) & (MATCH_STRIKE | MATCH_SLAM));
                assert(other->wear[move->effect.target] == move->effect.wear);
                assert(w->momentum == move->effect.momentum && match.clinch.owner < 0);
            }
        }
    }

    Match match = nearby(VOLT_MODEL, ATLAS_MODEL);
    open_clinch(&match, 0, QUICK_GRAPPLE);
    wait(&match, 80);
    assert(match.clinch.owner < 0);

    match = nearby(VOLT_MODEL, ATLAS_MODEL);
    step(&match, 0, (Input){.grapple = true, .grapple_released = true});
    assert(match.wrestler[0].move == QUICK_TIE_UP);
    wait(&match, moves[QUICK_TIE_UP].timing.contact);
    assert(match.clinch.owner == 0);

    match = nearby(VOLT_MODEL, ATLAS_MODEL);
    const Input simultaneous[FIGHTERS] = {{.grapple = true}, {.grapple = true}};
    match_update(&match, simultaneous);
    wait(&match, moves[QUICK_TIE_UP].timing.contact);
    assert(match.clinch.owner < 0 && match.wrestler[0].cue == LOST_GRIP && match.wrestler[1].cue == LOST_GRIP);

    match = nearby(VOLT_MODEL, ATLAS_MODEL);
    match.wrestler[1].wear[LEGS] = 60;
    match.wrestler[1].wear[ARMS] = 60;
    const Input running[FIGHTERS] = {{.z = -1}, {.z = 1}};
    match_update(&match, running);
    assert(fabsf(match.wrestler[0].z) > match.wrestler[1].z);
    assert(match_hold_ticks(&match.wrestler[1]) > match_hold_ticks(&match.wrestler[0]));
}

static void pressure_and_counters(void)
{
    for (int defender = 0; defender < FIGHTERS; ++defender) {
        const int attacker = 1 - defender;
        Match match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
        step(&match, attacker, (Input){.strike = true});
        MoveId id = match.wrestler[attacker].move;
        step(&match, defender, (Input){.reverse = true});
        assert(match.wrestler[defender].cue == MISSED_COUNTER);
        assert(wait(&match, moves[id].timing.contact-1) == MATCH_STRIKE);
        assert(match.wrestler[defender].wear[HEAD] > 0);
        assert(step(&match, defender, (Input){.reverse = true}) == 0);

        match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
        step(&match, attacker, (Input){.strike = true});
        id = match.wrestler[attacker].move;
        wait(&match, moves[id].timing.reverse_from - 1);
        assert(step(&match, defender, (Input){.reverse = true}) == MATCH_COUNTER);
        assert(match.wrestler[attacker].move == NO_MOVE);
        assert(match.wrestler[defender].momentum == 20);
        assert(match.result.objectives[defender] & LANDED_REVERSAL);
        assert(match.wrestler[defender].wear[HEAD] == 0);

        match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
        open_clinch(&match, attacker, STRONG_GRAPPLE);
        step(&match, attacker, (Input){.strike = true});
        wait(&match, moves[BODY_SLAM].timing.reverse_from - 1);
        assert(step(&match, defender, (Input){.reverse = true}) == MATCH_COUNTER);
        assert(match.clinch.owner < 0);
        assert(!match.wrestler[defender].down);
    }

    Match match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
    const Input both[FIGHTERS] = {{.strike = true}, {.strike = true}};
    match_update(&match, both);
    wait(&match, moves[VOLT_JAB].timing.contact);
    assert(match.wrestler[0].wear[HEAD] && match.wrestler[1].wear[HEAD]);

    // A short A edge in recovery must play once when the authored jab becomes available.
    match_start(&match, (MatchConfig){.lineup = {RELAMPAGO_MODEL, VOLT_MODEL}, .rules = &singles_rules});
    step(&match, 0, (Input){.strike = true});
    wait(&match, moves[FLASH_JAB].timing.duration - 6);
    step(&match, 0, (Input){.strike = true});
    wait(&match, 5);
    assert(match.wrestler[0].move == FLASH_JAB && match.wrestler[0].age == 0);
    wait(&match, moves[FLASH_JAB].timing.duration + 5);
    assert(match.wrestler[0].move == NO_MOVE);
    assert(match.wrestler[1].wear[HEAD] == 0);
}

static void finish_pin_and_rematch(void)
{
    for (int model = 0; model < ROSTER_COUNT; ++model) {
        Match match = nearby(model, (model + 1) % ROSTER_COUNT);
        Wrestler *w = &match.wrestler[0], *other = &match.wrestler[1];
        const MoveId id = wrestler_styles[model].finisher;
        const Move *move = &moves[id];
        step(&match, 0, (Input){.finish = true});
        assert(w->move == NO_MOVE && !other->down);
        w->momentum = move->cost + 25;
        step(&match, 0, (Input){.finish = true});
        assert(w->move == id && w->momentum == 25);
        wait(&match, move->timing.contact - 1);
        assert(!other->down);
        assert(wait(&match, 1) & MATCH_SLAM);
        assert(other->down == move->effect.knockdown);
        assert(match.result.objectives[0] & USED_FINISHER);
        wait(&match, move->timing.duration - move->timing.contact);
        assert(match_can_pin(&match, 0));
        step(&match, 0, (Input){.pin = true});
        assert(match.pin.cover == 0);
        const KickoutWindow window = match_kickout_window(&match);
        const int count = match.config.rules->count_ticks;
        assert(match.pin.width < 25);
        step(&match, 1, (Input){.grapple = true});
        assert(match.pin.attempted && match.pin.cover == 0);
        wait(&match, window.first - 1);
        step(&match, 1, (Input){.grapple = true});
        assert(match.pin.cover == 0);
        wait(&match, count - match.pin.ticks + window.first);
        assert(step(&match, 1, (Input){.grapple = true}) == MATCH_KICKOUT);
        assert(match.pin.cover < 0 && match.result.winner < 0);
        assert(!match_can_pin(&match, 0));

        wait(&match, 25);
        open_clinch(&match, 0, STRONG_GRAPPLE);
        step(&match, 0, (Input){.strike = true});
        wait(&match, moves[BODY_SLAM].timing.duration);
        step(&match, 0, (Input){.pin = true});
        assert(match.pin.cover == 0);
        wait(&match, count * match.config.rules->pin_counts - 1);
        assert(match.result.winner < 0);
        assert(wait(&match, 1) & MATCH_BELL);
        assert(match.result.winner == 0 && match.result.finish == PINFALL);
        assert(step(&match, 0, (Input){.reset = true}) == MATCH_BELL);
        assert(match.result.winner < 0 && match.result.finish == NO_FINISH && !match.frames);
        assert(match.config.lineup[0] == (FighterModel)model && !w->momentum && !other->wear[TORSO]);
    }
}

static void cpu_finishes(void)
{
    for (int level = 0; level < CPU_LEVELS; ++level) {
        for (int model = 0; model < ROSTER_COUNT; ++model) {
            Match match;
            CpuOpponent cpu;
            cpu_start(&cpu, 91+model);
            match_start(&match, (MatchConfig){.lineup = {(model+1)%ROSTER_COUNT,model}, .rules = &singles_rules});
            for (int i = 0; i < 3600 && match.result.winner < 0; ++i)
                step(&match, 1, cpu_input(&cpu, &match, level));
            assert(match.result.winner == 1 && match.result.finish == PINFALL);
        }
    }
}

int main(void)
{
    grapples_and_wear();
    pressure_and_counters();
    finish_pin_and_rematch();
    cpu_finishes();
    puts("Singles match regression tests passed");
    return 0;
}
