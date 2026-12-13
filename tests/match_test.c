#include "match.h"
#include "opponent.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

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

// Holding A is the wind-up for a strong grapple, so the grab itself is no slower to land than a quick one.
static void strong_grab_is_not_slower(void)
{
    assert(moves[STRONG_TIE_UP].timing.contact <= moves[QUICK_TIE_UP].timing.contact);
    assert(moves[STRONG_TIE_UP].timing.duration <= moves[QUICK_TIE_UP].timing.duration);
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
                static const MoveId expected[GRAPPLE_TIERS][GRAPPLE_TARGETS] = {
                    {SNAPDOWN, ARM_WRENCH, LEG_SWEEP}, {BODY_SLAM, SHOULDER_THROW, LEG_DROP}
                };
                const MoveId id = expected[tier][target];
                const Move *move = &moves[id];
                step(&match, player, (Input){.strike = true, .x = target == GRAPPLE_ARM ? -1 : 0,
                                             .z = target == GRAPPLE_LEG ? 1 : 0});
                assert(w->move == id && other->wear[move->effect.target] == 0);
                const int wear = match_scaled_wear(w, move), gain = match_scaled_gain(w, move);
                wait(&match, move->timing.contact - 1);
                assert(other->wear[move->effect.target] == 0);
                assert(wait(&match, 1) & (MATCH_STRIKE | MATCH_SLAM));
                assert(wear > 0 && other->wear[move->effect.target] == wear);
                assert(w->momentum == gain && match.clinch.owner < 0);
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
        wait(&match, match_counter_start(&match, defender) - 1);
        assert(step(&match, defender, (Input){.reverse = true}) == MATCH_COUNTER);
        assert(match.wrestler[attacker].move == NO_MOVE);
        assert(match.wrestler[defender].momentum == 20);
        assert(match.result.objectives[defender] & LANDED_REVERSAL);
        assert(match.wrestler[defender].wear[HEAD] == 0);

        match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
        open_clinch(&match, attacker, STRONG_GRAPPLE);
        step(&match, attacker, (Input){.strike = true});
        wait(&match, match_counter_start(&match, defender) - 1);
        assert(step(&match, defender, (Input){.reverse = true}) == MATCH_COUNTER);
        assert(match.clinch.owner < 0);
        assert(!match.wrestler[defender].down);
    }

    Match match = nearby(VOLT_MODEL, RELAMPAGO_MODEL);
    const Input both[FIGHTERS] = {{.strike = true}, {.strike = true}};
    match_update(&match, both);
    wait(&match, moves[VOLT_JAB].timing.contact);
    assert(match.wrestler[0].wear[HEAD] && match.wrestler[1].wear[HEAD]);

    // A short B edge in recovery must play once when the authored jab becomes available.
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
        // Late in a match: worn limbs, so a finisher and a strong throw can lead to a pinfall.
        other->wear[ARMS] = other->wear[LEGS] = 80;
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
        assert(other->down == match_knockdown_ticks(other, move) && other->down > 0);
        assert(match.result.objectives[0] & USED_FINISHER);
        wait(&match, move->timing.duration - move->timing.contact);
        assert(match_can_pin(&match, 0));
        step(&match, 0, (Input){.pin = true});
        assert(match.pin.cover == 0);
        const KickoutWindow window = match_kickout_window(&match);
        const int count = match.config.rules->count_ticks;
        assert(match.pin.width < 25);
        // A press before gold uses up this count's kickout, even if the next press lands in gold.
        step(&match, 1, (Input){.strike = true});
        assert(match.pin.attempted && match.pin.cover == 0);
        wait(&match, window.first - match.pin.ticks);
        assert(!(step(&match, 1, (Input){.strike = true}) & MATCH_KICKOUT));
        assert(match.pin.cover == 0);
        // The next count gives a fresh try.
        wait(&match, count - match.pin.ticks % count);
        wait(&match, window.first - match.pin.ticks % count);
        assert(step(&match, 1, (Input){.strike = true}) == MATCH_KICKOUT);
        assert(match.pin.cover < 0 && match.result.winner < 0);
        assert(!match_can_pin(&match, 0));

        wait(&match, 25);
        // A throw can leave the wrestlers outside tie-up range. Reset for the next pin fixture.
        w->x=-.43f; w->z=0; other->x=.43f; other->z=0; other->angle=3.14159265f;
        open_clinch(&match, 0, STRONG_GRAPPLE);
        step(&match, 0, (Input){.strike = true, .z = model==THUNDER_MODEL});
        wait(&match, moves[w->move].timing.duration);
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
            // An idle opponent must still be worn down before a pin wins, so allow two minutes.
            for (int i = 0; i < 7200 && match.result.winner < 0; ++i)
                step(&match, 1, cpu_input(&cpu, &match, level));
            assert(match.result.winner == 1 && match.result.finish == PINFALL);
        }
    }
}

static void complete_move_sets(void)
{
    int proposed = 0;
    for (int i = 1; i <= REQUIRED_SLOTS; ++i) {
        const MoveBinding *b = move_binding(i);
        assert(b && move_slot(b->context, b->command) == i);
        proposed += b->proposed;
        for (int set = 0; set < SET_COUNT; ++set) {
            const MoveAssignment *p = move_assignment(set, i);
            assert(p && p->action[0] && p->move > NO_MOVE && p->move < MOVE_COUNT);
            const Move *move = &moves[p->move];
            assert(move->name && move->timing.duration > move->timing.contact);
        }
        for (int model = 0; model < ROSTER_COUNT; ++model)
            assert(wrestler_move(model,b->context,b->command) ==
                   move_assignment(wrestler_styles[model].set,i)->move);
    }
    assert(proposed == 79 && REQUIRED_SLOTS == 139);
    assert(!move_binding(0) && !move_binding(140) && !move_assignment(SET_COUNT,1));
    assert(!wrestler_move(REFEREE_MODEL,CTX_FRONT_QUICK,CMD_A));
    assert(!move_slot(CTX_REAR_QUICK,CMD_SPECIAL));
    assert(wrestler_styles[BLAZE_MODEL].set==SET_blaze);
    assert(wrestler_styles[THUNDER_MODEL].set==SET_thunder);
    assert(!strcmp(move_assignment(SET_blaze,17)->action,"HighArc"));
    assert(!strcmp(move_assignment(SET_thunder,17)->action,"ThunderFall"));
    assert(moves[wrestler_move(VOLT_MODEL,CTX_TEAM_FRONT,CMD_A)].position == ASSIST_MOVE);
}

static void all_tie_buttons(void)
{
    for (int model = 0; model < ROSTER_COUNT; ++model) {
        for (int i = 1; i <= 26; ++i) {
            const MoveBinding *slot = move_binding(i);
            const bool rear = i >= 18;
            const bool strong = rear ? i >= 22 : i >= 9;
            Match m = nearby(model, (model+1)%ROSTER_COUNT);
            if (rear) m.wrestler[1].angle = 0;
            open_clinch(&m,0,strong ? STRONG_GRAPPLE : QUICK_GRAPPLE);
            assert(m.clinch.rear == rear);
            Input input = {0};
            switch (slot->command) {
            case CMD_A: input.grapple = true; break;
            case CMD_B: input.strike = true; break;
            case CMD_DIR_A: case CMD_SIDE_A: input.grapple = true; input.x = 1; break;
            case CMD_DIR_B: case CMD_SIDE_B: input.strike = true; input.x = -1; break;
            case CMD_UP_A: input.grapple = true; input.z = -1; break;
            case CMD_UP_B: input.strike = true; input.z = -1; break;
            case CMD_DOWN_A: input.grapple = true; input.z = 1; break;
            case CMD_DOWN_B: input.strike = true; input.z = 1; break;
            case CMD_SPECIAL:
                input.finish = true;
                step(&m,0,input);
                assert(!m.wrestler[0].move);
                m.wrestler[0].momentum = MOMENTUM_LIMIT;
                break;
            default: assert(0);
            }
            step(&m,0,input);
            MoveId id = wrestler_move(model,slot->context,slot->command);
            if (m.wrestler[0].move!=id) fprintf(stderr,"slot %d got %d expected %d\n",i,m.wrestler[0].move,id);
            assert(m.wrestler[0].move == id && id != NO_MOVE);
            assert(wait(&m,moves[id].timing.contact) & (MATCH_SLAM | MATCH_STRIKE));
            assert(m.clinch.owner < 0);
        }
    }
}

static void attack_commands(void)
{
    Match m = nearby(VOLT_MODEL,ATLAS_MODEL);
    step(&m,0,(Input){.strike=true,.strike_held=true});
    assert(!m.wrestler[0].move);
    step(&m,0,(Input){.strike_released=true});
    assert(m.wrestler[0].move == VOLT_JAB);
    m = nearby(VOLT_MODEL,ATLAS_MODEL);
    for (int i=0; i<STRONG_STRIKE_HOLD; ++i)
        step(&m,0,(Input){.strike=i==0,.strike_held=true,.x=1});
    assert(m.wrestler[0].move == wrestler_move(VOLT_MODEL,CTX_STANDING,CMD_DIR_HOLD_B));
    m = nearby(VOLT_MODEL,ATLAS_MODEL);
    step(&m,0,(Input){.run=true,.grapple=true,.strike=true});
    assert(m.wrestler[0].move == wrestler_move(VOLT_MODEL,CTX_RUN,CMD_AB));
    m = nearby(VOLT_MODEL,ATLAS_MODEL);
    m.wrestler[1].down = 95;
    step(&m,0,(Input){.strike=true});
    MoveId id = wrestler_move(VOLT_MODEL,CTX_SUPINE,CMD_B);
    assert(m.wrestler[0].move == id);
    assert(wait(&m,moves[id].timing.contact) & MATCH_SLAM);
    m = nearby(VOLT_MODEL,ATLAS_MODEL);
    m.wrestler[1].down = 2;
    step(&m,0,(Input){.strike=true});
    assert(!(wait(&m,moves[id].timing.contact) & MATCH_SLAM));
}

static void singles_routes(void)
{
    // Slot numbers here are the controller contract, independent of the generated tables.
    for (int model = 0; model < ROSTER_COUNT; ++model) {
        for (int i = 29; i <= 64; ++i) {
            if (i > 35 && i < 43) continue;
            if (i > 49 && i != 54 && i != 58 && i != 60 && i != 62 && i != 64) continue;
            Match m = nearby(model, (model+1)%ROSTER_COUNT);
            if (i == 31 || i == 32) m.wrestler[1].x = .80f;
            if (i == 48 || i == 54 || i == 58) m.wrestler[1].angle = 0;
            if (i >= 49) m.wrestler[1].down = m.wrestler[1].down_duration = 140;
            const bool a = i == 35 || i == 44 || i == 46 || i == 47 || i == 48 || i == 54 || i == 60;
            const bool special = i == 58 || i == 62;
            const bool hold = i == 33 || i == 34;
            const bool dir = i == 30 || i == 32 || i == 34 || i == 45 || i == 46;
            m.wrestler[0].momentum = 100;
            step(&m,0,(Input){.x=dir,.grapple=a,.finish=special,.run=i>=43 && i<=49,
                 .strike=i<=46 || i==49 || i==64,.strike_held=hold});
            for (int t=1; hold && t<STRONG_STRIKE_HOLD; ++t)
                step(&m,0,(Input){.strike_held=true,.x=dir});
            MoveId id = move_assignment(wrestler_styles[model].set,i)->move;
            assert(id && m.wrestler[0].move == id);
            assert(wait(&m,moves[id].timing.contact) & (MATCH_STRIKE | MATCH_SLAM));
        }
    }
}

static void opening_exchanges(void)
{
    Match m=nearby(BLAZE_MODEL,THUNDER_MODEL);
    Wrestler *a=&m.wrestler[0], *b=&m.wrestler[1];
    open_clinch(&m,1,STRONG_GRAPPLE);
    step(&m,1,(Input){.strike=true});
    assert(b->playing==PAIR_BodyBlow);
    wait(&m,moves[b->move].timing.contact);
    assert(a->wear[TORSO]>0 && a->stagger && !a->down && !match_can_pin(&m,1));

    m=nearby(BLAZE_MODEL,VOLT_MODEL);
    open_clinch(&m,1,STRONG_GRAPPLE);
    step(&m,1,(Input){.strike=true,.x=1});
    assert(b->move==SHOULDER_THROW && b->playing==PAIR_HipToss);
    wait(&m,moves[SHOULDER_THROW].timing.duration);
    assert(a->landed && a->down && match_can_pin(&m,1));
    CpuOpponent cpu;
    cpu_start(&cpu,91);
    assert(!cpu_input(&cpu,&m,HARD_CPU).pin);
    step(&m,1,(Input){.pin=true});
    assert(m.pin.cover==1);
    assert(wait(&m,m.config.rules->count_ticks+9) & MATCH_KICKOUT);
    assert(m.pin.cover<0 && m.result.winner<0);

    for (int i=0;i<2;++i) {
        m=nearby(i?THUNDER_MODEL:BLAZE_MODEL,i?BLAZE_MODEL:THUNDER_MODEL);
        open_clinch(&m,0,STRONG_GRAPPLE);
        a->momentum=100;
        step(&m,0,(Input){.gesture=1});
        assert(a->playing==(i?PAIR_ThunderFall:PAIR_HighArc));
        wait(&m,moves[a->move].timing.contact-1);
        assert(!b->down && !match_damage(b));
        assert(wait(&m,1)&MATCH_SLAM);
        assert(b->landed && b->down && b->finisher_down);
        wait(&m,moves[a->move].timing.duration-a->age);
        assert(!a->playing && match_can_pin(&m,0));
    }
}
// Repeats do less, momentum swings both ways, and a fresh wrestler can't be pinned.
static void match_flow(void)
{
    Match m = nearby(VOLT_MODEL, ATLAS_MODEL);
    Wrestler *a = &m.wrestler[0], *b = &m.wrestler[1];
    const Move *slam = &moves[BODY_SLAM];
    const int first = match_scaled_wear(a, slam);
    a->recent[0] = BODY_SLAM;
    assert(match_scaled_wear(a, slam) * 2 <= first + 1 && match_scaled_gain(a, slam) < slam->effect.momentum);

    b->momentum = 50;
    a->recent[0] = NO_MOVE;
    open_clinch(&m, 0, STRONG_GRAPPLE);
    step(&m, 0, (Input){.strike = true});
    wait(&m, moves[a->move].timing.contact);
    assert(b->momentum < 50 && a->momentum > 0);

    assert(match_condition(b) < 38);
    wait(&m, moves[a->move].timing.duration);
    if (match_can_pin(&m, 0)) {
        step(&m, 0, (Input){.pin = true});
        assert(wait(&m, m.config.rules->count_ticks + 9) & MATCH_KICKOUT);
    }
}

int main(void)
{
    match_flow();
    complete_move_sets();
    all_tie_buttons();
    singles_routes();
    attack_commands();
    grapples_and_wear();
    strong_grab_is_not_slower();
    pressure_and_counters();
    finish_pin_and_rematch();
    opening_exchanges();
    cpu_finishes();
    puts("Singles match regression tests passed");
    return 0;
}
