// Host-only unit tests. No ROM, emulator, graphics or match simulation.
#include "controls.h"
#include "motion.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static Match nearby(void)
{
    Match m;
    match_start(&m, (FighterModel[]){VOLT_MODEL, ATLAS_MODEL});
    m.wrestler[0].x = -.44f;
    m.wrestler[1].x = .44f;
    return m;
}

static void input_edges(void)
{
    Clinch grip = {.owner = -1};
    Input in = {0};
    bool tilted = false;
    capture_input(&in, &tilted, (PadSample){.b_pressed=true}, &grip, 0);
    capture_input(&in, &tilted, (PadSample){.stick_x=8}, &grip, 0);
    assert(in.punch && !in.grapple && in.x == 0);
    consume_buttons(&in);
    assert(!in.punch);
    PadSample pad = {.a_pressed=true, .a_down=true, .stick_y=72};
    capture_input(&in, &tilted, pad, &grip, 1);
    assert(in.grapple && in.grapple_held && !in.stick_flick && in.z == -1);
    consume_buttons(&in);
    assert(!in.grapple && in.grapple_held && in.z == -1);
    pad.a_pressed = false;
    pad.dpad_x = 1;
    capture_input(&in, &tilted, pad, &grip, 1);
    assert(in.x == 1 && in.z == 0 && !in.grapple);
    grip = (Clinch){.owner=1, .strong=true};
    capture_input(&in, &tilted, pad, &grip, 1);
    assert(!in.stick_flick);
    capture_input(&in, &tilted, (PadSample){0}, &grip, 1);
    capture_input(&in, &tilted, pad, &grip, 1);
    assert(in.stick_flick);
    consume_buttons(&in);
    capture_input(&in, &tilted, pad, &grip, 1);
    assert(!in.stick_flick);
}

static void standing_inputs(void)
{
    for (int i=0; i<FIGHTERS; ++i) {
        Match m = nearby();
        Input in[FIGHTERS] = {0};
        in[i] = (Input){.x=1, .z=-1};
        const float x = m.wrestler[i].x;
        match_update(&m, in);
        const Rig *rig=&rigs[m.lineup[i]];
        const float meters=hypotf(m.wrestler[i].x-x, m.wrestler[i].z);
        const float cycle_seconds=(rig->solo[CLIP_WALK].count-1)/24.f;
        assert(meters>0 && meters<=.043f);
        assert(fabsf(meters*MATCH_HZ*cycle_seconds-rig->stride)<.00001f);
        Match straight=nearby();
        in[i]=(Input){.x=1};
        match_update(&straight,in);
        assert(fabsf(meters-(straight.wrestler[i].x-x))<.00001f);
        assert(!m.wrestler[1-i].walk && !m.wrestler[1-i].move);

        m = nearby();
        in[i] = (Input){.punch=true, .z=1};
        match_update(&m, in);
        assert(m.wrestler[i].move == PUNCH && m.wrestler[i].age == 0);
        assert(!m.wrestler[i].walk);
        m.wrestler[i].age = moves[PUNCH].timing.contact - 1;
        in[i] = (Input){0};
        assert(match_update(&m, in) == MATCH_PUNCH);
        assert(m.wrestler[1-i].recoil == RECOIL_TICKS);
        assert(match_update(&m, in) == MATCH_QUIET);

        m = nearby();
        in[i] = (Input){.grapple=true, .grapple_held=true};
        match_update(&m, in);
        assert(m.wrestler[i].move == GRAB && m.wrestler[i].age == 0);
        m.wrestler[i].age = moves[GRAB].timing.contact - 1;
        in[i].grapple = false;
        match_update(&m, in);
        assert(m.clinch.owner == i && !m.clinch.strong);
        m.clinch.elapsed = STRONG_TICKS - moves[GRAB].timing.contact - 1;
        match_update(&m, in);
        assert(m.clinch.strong && m.wrestler[i].move == NO_MOVE);
        in[i] = (Input){0};
        in[1-i] = (Input){.grapple=true, .punch=true, .stick_flick=true, .x=1};
        match_update(&m, in);
        assert(m.clinch.owner == i && !m.wrestler[0].move && !m.wrestler[1].move);
        m.clinch.elapsed = CLINCH_TICKS-1;
        match_update(&m, in);
        assert(m.clinch.owner == -1);
    }
}

static void ranges(void)
{
    const Input none[FIGHTERS] = {0};
    for (MoveId id=PUNCH; id<=GRAB; ++id) {
        Match m = nearby();
        m.wrestler[1].x = 2;
        m.wrestler[0].move = id;
        m.wrestler[0].age = moves[id].timing.contact-1;
        assert(match_update(&m, none) == MATCH_QUIET);
        assert(!m.wrestler[1].recoil && m.clinch.owner == -1);
    }
    Match m = nearby();
    m.wrestler[0].move = GRAB;
    m.wrestler[0].age = moves[GRAB].timing.contact-1;
    m.wrestler[1].angle = 0;
    match_update(&m, none);
    assert(m.clinch.rear && !m.clinch.corner && !m.clinch.strong);
    assert(clinch_signature(&m)==NO_MOVE);
    m = nearby();
    m.wrestler[0] = (Wrestler){.x=1.85f,.z=2.7f,.move=GRAB,.age=moves[GRAB].timing.contact-1};
    m.wrestler[1].x = m.wrestler[1].z = 2.7f;
    match_update(&m, none);
    assert(m.clinch.corner && !m.clinch.rear);
}

static void release_and_recovery(void)
{
    Match m = nearby();
    m.wrestler[1].landing = ON_BACK;
    m.wrestler[1].rise = 1;
    Input in[FIGHTERS] = {{.x=-1, .punch=true}, {.grapple=true}};
    const float start = m.wrestler[0].x;
    match_update(&m, in);
    assert(m.wrestler[0].x<start && m.wrestler[1].landing==UPRIGHT);
    assert(!m.wrestler[0].move && !m.wrestler[1].move && m.clinch.owner==-1);

    m = nearby();
    m.clinch = (Clinch){.owner=1, .strong=true};
    in[0] = (Input){0};
    in[1] = (Input){.stick_flick=true};
    match_update(&m, in);
    assert(m.wrestler[1].move==FURNACE_DROP);
    m.wrestler[1].age = moves[FURNACE_DROP].timing.contact-1;
    assert(match_update(&m, in)==MATCH_IMPACT);
    m.wrestler[1].age = moves[FURNACE_DROP].timing.duration-1;
    match_update(&m, in);
    assert(m.wrestler[0].rise==RISE_TICKS && !m.wrestler[1].rise && m.clinch.owner==-1);
}

static void seated_handoff(void)
{
    const Input none[FIGHTERS] = {0};
    Match m=nearby();
    m.clinch=(Clinch){.owner=0, .angle=.37f};
    m.wrestler[0].move=CAT_SeatSnap;
    m.wrestler[0].age=moves[CAT_SeatSnap].timing.duration-1;
    match_update(&m,none);
    const Wrestler *a=&m.wrestler[0], *b=&m.wrestler[1];
    assert(b->landing==SEATED && b->rise==RISE_TICKS);
    assert(a->recovery==PAIR_SeatSnap && b->recovery==PAIR_SeatSnap);
    assert(cosf(b->angle-.37f)<-.999f);
    const float heading=b->angle;
    match_update(&m,(Input[FIGHTERS]){{.z=-1}});
    assert(a->recovery==PAIR_NONE && b->recovery==PAIR_SeatSnap);
    assert(b->angle==heading);
    // Even if the other wrestler has moved behind, getting up cannot
    // contain an instantaneous half turn on the final tick.
    m.wrestler[0].x=b->x+1;
    m.wrestler[0].z=b->z;
    m.wrestler[1].rise=13;
    for (int i=0;i<13;++i) {
        float previous=b->angle;
        match_update(&m,none);
        assert(cosf(b->angle-previous)>.96f);
    }
    assert(b->rise==0 && b->recovery==PAIR_NONE && cosf(b->angle)>.999f);
}

static int grapple_tables(void)
{
    int total = 0;
    const Input directions[] = {{0}, {.x=1}, {.z=-1}, {.z=1}};
    const MoveCommand front[][2] = {
        {CMD_A,CMD_B}, {CMD_SIDE_A,CMD_SIDE_B}, {CMD_UP_A,CMD_UP_B}, {CMD_DOWN_A,CMD_DOWN_B}
    };
    const MoveContext contexts[] = {
        CTX_FRONT_QUICK, CTX_FRONT_STRONG, CTX_REAR_QUICK, CTX_REAR_STRONG,
        CTX_CORNER_FRONT_QUICK, CTX_CORNER_FRONT_STRONG, CTX_CORNER_REAR_QUICK, CTX_CORNER_REAR_STRONG
    };
    for (int model=0; model<ROSTER_COUNT; ++model) {
        int count = 0;
        Match m = nearby();
        m.lineup[0] = (FighterModel)model;
        for (int c=0; c<8; ++c) {
            m.clinch = (Clinch){.owner=0, .strong=c&1, .rear=c&2, .corner=c&4};
            const int n = m.clinch.corner ? 1 : m.clinch.rear ? 2 : 4;
            for (int j=0; j<2*n+m.clinch.strong; ++j) {
                Input selection[FIGHTERS] = {0};
                const bool signature = j==2*n;
                const bool a = j%2==0;
                MoveCommand cmd;
                MoveId move;
                if (signature) {
                    cmd = CMD_SPECIAL;
                    selection[0].stick_flick = true;
                    move = clinch_signature(&m);
                } else {
                    selection[0] = directions[j/2];
                    selection[0].grapple = a;
                    selection[0].punch = !a;
                    cmd = m.clinch.rear && j>=2 ? (a ? CMD_DIR_A : CMD_DIR_B) : front[j/2][j%2];
                    move = clinch_choice(&m, &selection[0], a);
                }
                assert(move>GRAB && move<MOVE_COUNT);
                assert(move==wrestler_move((FighterModel)model, contexts[c], cmd));
                const Move *def = &moves[move];
                assert(def->name && def->timing.contact>0 && def->timing.duration>def->timing.contact);
                assert(def->animation==ANIM_RECORDED && def->pair!=PAIR_NONE);
                assert(pair_defs[def->pair].frames>=2);
                Match chosen = m;
                match_update(&chosen, selection);
                assert(chosen.wrestler[0].move==move);
                const MoveTiming timing = motion_timing(&chosen.clinch,def);
                chosen.wrestler[0].age = timing.contact-2;
                assert(match_update(&chosen,(Input[FIGHTERS]){0})==MATCH_QUIET);
                MatchEvent expected = def->landing==UPRIGHT ? MATCH_PUNCH : MATCH_IMPACT;
                assert(match_update(&chosen,(Input[FIGHTERS]){0})==expected);
                assert(match_update(&chosen,(Input[FIGHTERS]){0})==MATCH_QUIET);
                if (move==CAT_VerticalSuplex) {
                    assert(timing.contact==(m.clinch.strong ? 127 : 113));
                    assert(timing.duration==(m.clinch.strong ? 244 : 230));
                    chosen.wrestler[0].age = timing.duration-2;
                    match_update(&chosen,(Input[FIGHTERS]){0});
                    assert(chosen.clinch.owner==0 && chosen.wrestler[0].move==move);
                } else {
                    assert(timing.duration==def->timing.duration && timing.contact==def->timing.contact);
                }
                chosen.wrestler[0].age = timing.duration-1;
                match_update(&chosen, (Input[FIGHTERS]){0});
                assert(chosen.clinch.owner==-1 && chosen.wrestler[0].move==NO_MOVE);
                assert((chosen.wrestler[1].rise>0) == (def->landing!=UPRIGHT));
                ++count;
            }
        }
        assert(count==36);
        total+=count;
    }
    assert(wrestler_move(VOLT_MODEL,CTX_FRONT_QUICK,CMD_UP_B)==CAT_HipToss);
    assert(wrestler_move(ATLAS_MODEL,CTX_FRONT_QUICK,CMD_UP_B)==CAT_VerticalSuplex);
    assert(wrestler_move(VOLT_MODEL,CTX_FRONT_QUICK,CMD_SPECIAL)==NO_MOVE);
    assert(wrestler_move(REFEREE_MODEL,CTX_FRONT_QUICK,CMD_A)==NO_MOVE);
    return total;
}

int main(void)
{
    input_edges();
    standing_inputs();
    ranges();
    release_and_recovery();
    seated_handoff();
    const int assignments = grapple_tables();
    printf("Passed: input sampling, walking, punch and grapple transitions, %d grapple assignments.\n", assignments);
    return 0;
}
