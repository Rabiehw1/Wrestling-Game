#include "match.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static Match start(int model)
{
    Match m;
    match_start(&m,(MatchConfig){{model,(model+1)%ROSTER_COUNT},&singles_rules});
    m.wrestler[0].x=-.45f;
    m.wrestler[1].x=.45f;
    return m;
}

static unsigned tick(Match *m,Input in)
{
    return match_update(m,(Input[2]){in,{.x=0}});
}

static void advance(Match *m,int ticks)
{
    for (int t=0;t<ticks;++t) tick(m,(Input){0});
}

static void down(Wrestler *w,GroundPose pose)
{
    w->ground=pose;
    w->down=w->down_duration=180;
}

static void incoming(Match *m,MoveContext ctx,MoveCommand cmd)
{
    Wrestler *b=&m->wrestler[1];
    b->move=wrestler_move(m->config.lineup[1],ctx,cmd);
    assert(b->move);
    b->age=match_counter_start(m,1-(int)(b-m->wrestler));
}

static void check_route(int model,int slot)
{
    Match m=start(model);
    Wrestler *a=&m.wrestler[0],*b=&m.wrestler[1];
    MoveId want=move_assignment(wrestler_styles[model].set,slot)->move;
    Input in={0};
    a->momentum=100;
    if (slot==27 || slot==28 || slot==86 || slot==87) {
        bool rear=slot!=86;
        bool corner=slot>=86;
        m.clinch=(Clinch){.owner=1,.tier=slot==28,.rear=rear,.corner=corner,.left=55};
        incoming(&m,corner?(rear?CTX_CORNER_REAR_QUICK:CTX_CORNER_FRONT_QUICK):
                 (slot==27?CTX_REAR_QUICK:CTX_REAR_STRONG),CMD_A);
        in.reverse=true;
    } else if (slot==36) {
        in.duck=in.strike=true;
    } else if (slot>=37 && slot<=41) {
        incoming(&m,slot<39?CTX_STANDING_CLOSE:CTX_STANDING_FAR,CMD_B);
        in.counter=true;
        in.strike=slot==37 || slot==40;
        in.grapple=slot==39;
        in.gesture=slot==38 || slot==41;
    } else if (slot==42) {
        in.x=1;
    } else if (slot==53) {
        in.run=in.reverse=true;
        in.z=1;
    } else if (slot<=67) {
        bool seated=slot==51 || slot==52 || slot==56 || slot==57 || slot==66 || slot==67;
        down(b,seated?SEATED:PRONE);
        if (slot==52 || slot==55 || slot==57 || slot==59 || slot==67) b->angle=0;
        in.run=slot<=52;
        in.strike=slot<=52 || slot>=65;
        in.finish=slot==59 || slot==63;
        in.grapple=!in.finish && !in.strike;
    } else if (slot<=75) {
        if (slot==72) {
            a->state=CORNERED;
            in.counter=true;
        } else {
            b->state=slot<73?CORNERED:HANGING;
            b->state_ticks=150;
            in.strike=true;
            in.x=slot==69 || slot==74;
            in.run=slot==70 || slot==71 || slot==75;
            in.grapple=slot==71;
        }
    } else if (slot<=85) {
        m.clinch=(Clinch){.owner=0,.left=66,.corner=true,.rear=slot>=81,.tier=(slot-76)%5>=2};
        in.grapple=slot==76 || slot==78 || slot==81 || slot==83;
        in.gesture=slot==80 || slot==85;
        in.strike=!in.grapple && !in.gesture;
    } else if (slot<=96) {
        a->zone=slot==95?MAT:PERCHED;
        a->x=a->z=2.8f;
        b->x=2; b->z=2.2f;
        if (slot==89 || slot==92) { b->zone=FLOOR_ZONE; b->x=4.28f; }
        if (slot>=91 && slot<=93) down(b,SUPINE);
        if (slot==96) a->momentum=0;
        in.gesture=slot==90 || slot==93 || slot>=95;
        in.grapple=slot==94;
        in.strike=!in.gesture && !in.grapple;
    } else if (slot==100 || slot==112) {
        a->zone=slot==100?APRON_EDGE:MAT;
        b->zone=slot==100?MAT:APRON_EDGE;
        a->x=slot==100?3.49f:2.6f;
        b->x=slot==100?2.6f:3.49f;
        a->angle=3.14159f; b->angle=0;
        incoming(&m,slot==100?CTX_TO_APRON:CTX_FROM_APRON,CMD_A);
        in.reverse=true;
    } else if (slot<=99 || (slot>=109 && slot<=111)) {
        bool from=slot>=109;
        a->zone=from?APRON_EDGE:MAT;
        b->zone=from?MAT:APRON_EDGE;
        a->x=from?3.49f:2.6f;
        b->x=from?2.6f:3.49f;
        in.x=from;
        in.gesture=slot==99 || slot==111;
        in.grapple=!in.gesture;
        in.grapple_held=slot==98 || slot==110;
    } else if (slot<=106) {
        a->x=2.79f;
        b->x=1.70f;
        if (slot>=102 && slot<=104) { b->zone=FLOOR_ZONE; b->x=4.28f; }
        if (slot==106) { a->state=SELF_RETURN; a->vx=-1; a->state_ticks=24; }
        in.strike=slot==101 || slot==102 || slot==106;
        in.grapple=slot==103 || slot==104;
        in.x=slot==104;
        in.gesture=slot==105;
        in.run=in.grapple || in.gesture;
    } else if (slot<=118) {
        a->zone=APRON_EDGE; a->x=3.49f;
        b->x=2.65f;
        if (slot==108 || slot==113 || slot==114) { b->zone=FLOOR_ZONE; b->x=4.28f; }
        if (slot==116) down(b,SUPINE);
        if (slot==118) a->momentum=0;
        in.strike=slot<=108;
        in.grapple=slot>=113 && slot<=116;
        in.run=slot==114;
        in.gesture=slot>=117;
    } else if (slot<=124 || slot==135) {
        b->state=RETURNING; b->state_ticks=80; b->vx=-2.5f;
        b->whip_tier=slot>=122?STRONG_GRAPPLE:QUICK_GRAPPLE;
        in.strike=slot==119;
        in.grapple=slot!=119 && slot!=124;
        in.grapple_held=slot==121 || slot==123;
        in.gesture=slot==124;
        in.assist=slot==135;
    } else if (slot<=131) {
        if (slot==131) {
            assert(match_presentation(model,false)==want);
            return;
        }
        if (slot==130) m.result.winner=0;
        if (slot<128) a->momentum=0;
        in.gesture=slot<=127?slot-124:1;
        in.duck=slot==129;
    } else if (slot==139) {
        incoming(&m,CTX_TEAM_FRONT,CMD_A);
        b->assisting=true;
        in.reverse=true;
    } else {
        if (slot==133) b->angle=0;
        if (slot==137 || slot==138) {
            a->zone=slot==137?MAT:APRON_EDGE;
            a->x=slot==137?2.8f:3.49f;
            b->x=2.05f;
        }
        in.x=slot==134;
        in.assist=true;
        in.grapple=slot<136;
        in.strike=!in.grapple;
    }
    tick(&m,in);
    if (in.grapple_held) {
        in.grapple=false;
        for (int t=0;t<11;++t) tick(&m,in);
    }
    MoveId actual=slot==42?a->motion:a->move;
    if (actual!=want) fprintf(stderr,"slot %d wanted %s, got %d\n",slot,moves[want].name,actual);
    assert(want && actual==want);
    const Move *move=&moves[want];
    if (move->position==POSE_MOVE) return;
    int wear=b->wear[move->effect.target];
    advance(&m,move->timing.contact);
    if (wear==b->wear[move->effect.target]) fprintf(stderr,"slot %d missed\n",slot);
    assert(b->wear[move->effect.target]>wear);
    if (move->submission) assert(m.hold.owner==0);
    if (move->invert) assert(b->state==HANGING);
}

static void sequences(int model)
{
    Match m=start(model);
    Wrestler *a=&m.wrestler[0], *b=&m.wrestler[1];
    tick(&m,(Input){.grapple=true});
    advance(&m,moves[QUICK_TIE_UP].timing.contact);
    assert(m.clinch.owner==0);
    Match tied=m;
    tick(&m,(Input){.whip=true,.x=1,.z=1});
    advance(&m,50);
    assert(b->state==CORNERED);
    for (int t=0;t<100 && hypotf(b->x-a->x,b->z-a->z)>.95f;++t)
        tick(&m,(Input){.x=b->x-a->x,.z=b->z-a->z});
    for (int t=0;t<match_hold_ticks(a);++t)
        tick(&m,(Input){.grapple=!t,.grapple_held=true});
    assert(a->move==STRONG_TIE_UP);
    advance(&m,moves[a->move].timing.contact);
    assert(m.clinch.owner==0 && m.clinch.corner);
    tick(&m,(Input){.grapple=true});
    advance(&m,moves[a->move].timing.contact);
    assert(b->state==HANGING);
    advance(&m,181);
    assert(b->down && b->state==FREE);

    m=tied;
    tick(&m,(Input){.whip=true,.x=1});
    for (int t=0;t<90 && (b->state!=RETURNING || b->x-a->x>.95f);++t) advance(&m,1);
    assert(b->state==RETURNING);
    for (int t=0;t<12;++t) tick(&m,(Input){.grapple=!t,.grapple_held=true});
    assert(a->move==wrestler_move(model,CTX_REBOUND_QUICK,CMD_HOLD_A));
    advance(&m,moves[a->move].timing.contact);
    assert(b->state==FREE && (b->down || b->stagger));

    m=start(model);
    a->x=2.8f;
    tick(&m,(Input){.cross=true});
    assert(a->zone==APRON_EDGE);
    tick(&m,(Input){.cross=true,.run=true});
    assert(a->zone==FLOOR_ZONE);
    tick(&m,(Input){.cross=true});
    tick(&m,(Input){.cross=true});
    assert(a->zone==MAT);

    m=start(model);
    a->x=a->z=2.8f;
    b->x=b->z=1.65f;
    tick(&m,(Input){.cross=true});
    assert(a->zone==PERCHED);
    tick(&m,(Input){.strike=true,.strike_held=true});
    tick(&m,(Input){.strike_released=true});
    assert(moves[a->move].position==DIVE_MOVE);
    Match flying=m;
    advance(&m,match_counter_start(&m,1-(int)(a-m.wrestler)));
    assert(match_counter_open(&m,1));
    match_update(&m,(Input[2]){{.x=0},{.reverse=true}});
    assert(a->zone==MAT && !a->move && !a->lift && a->stagger);
    m=flying;
    int contact=moves[a->move].timing.contact;
    for (int t=0;t<contact;++t) match_update(&m,(Input[2]){{.x=0},{.x=-1,.run=true}});
    assert(a->zone==MAT && !b->down && !b->stagger);

    m=start(model);
    down(b,SUPINE);
    tick(&m,(Input){.grapple=true});
    advance(&m,moves[a->move].timing.contact);
    assert(m.hold.owner==0 && b->down);
    Match locked=m;
    tick(&m,(Input){.release=true});
    assert(m.hold.owner<0 && !a->move);
    m=locked;
    for (int t=0;t<6;++t) match_update(&m,(Input[2]){{.x=0},{.strike=true}});
    assert(m.hold.owner<0 && m.result.winner<0);
    m=locked;
    b->x=m.config.rules->boundary-.1f;
    for (int t=0;t<3;++t) match_update(&m,(Input[2]){{.x=0},{.x=1}});
    assert(m.hold.owner<0 && m.result.winner<0);
    m=locked;
    b->wear[m.hold.target]=90;
    advance(&m,60);
    assert(m.result.finish==SUBMISSION && m.result.winner==0);
}

int main(void)
{
    for (int i=0;i<ROSTER_COUNT;++i) {
        sequences(i);
        int count=0;
        for (int slot=1;slot<=REQUIRED_SLOTS;++slot) {
            if (slot<=26 || (slot>=29 && slot<=35) || (slot>=43 && slot<=49) ||
                slot==54 || slot==58 || slot==60 || slot==62 || slot==64) continue;
            check_route(i,slot);
            ++count;
        }
        assert(count==94);
    }
    puts("94 additional contexts passed for each wrestler");
}
