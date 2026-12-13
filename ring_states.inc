// Contextual match rules shared by local players and the CPU. Included by match.c.
static float edge(const Wrestler *w)
{
    return fmaxf(fabsf(w->x),fabsf(w->z));
}

static bool at_pad(const Match *m,const Wrestler *w)
{
    return w->zone==MAT && fminf(fabsf(w->x),fabsf(w->z)) >= m->config.rules->boundary-.38f;
}

static void zone(Match *m,Wrestler *w,RingZone next)
{
    float limit=m->config.rules->boundary;
    w->zone=next;
    w->state=FREE;
    w->state_ticks=0;
    w->lift=0;
    if (next==MAT || next==PERCHED) {
        move_to(w,w->x,w->z,m->config.rules);
        if (next==PERCHED) {
            w->x=copysignf(limit+.31f,w->x);
            w->z=copysignf(limit+.31f,w->z);
        }
        return;
    }
    float *axis=fabsf(w->x)>fabsf(w->z)?&w->x:&w->z;
    float *along=axis==&w->x?&w->z:&w->x;
    *axis=copysignf(next==APRON_EDGE?3.49f:4.28f,*axis);
    *along=clampf(*along,-limit,limit);
}

static bool grounded_context(const Wrestler *a,const Wrestler *b,MoveContext ctx)
{
    if (!b->down || a->zone!=b->zone) return false;
    switch (ctx) {
    case CTX_HEAD_PRONE: case CTX_LEGS_PRONE: case CTX_RUN_PRONE: case CTX_PRONE:
        return b->ground==PRONE;
    case CTX_SEATED_BACK: case CTX_HEAD_SEATED_BACK: case CTX_RUN_SEATED_BACK:
    case CTX_SEATED_FRONT: case CTX_HEAD_SEATED_FRONT: case CTX_RUN_SEATED_FRONT:
        return b->ground==SEATED;
    default: return b->ground==SUPINE;
    }
}

static void ground_action(Match *m,int i,bool grab,bool special)
{
    Wrestler *a=&m->wrestler[i], *b=&m->wrestler[1-i];
    bool back=behind(a,b), run=a->running && !special;
    MoveContext ctx;
    if (b->ground==SEATED) {
        if (special) return;
        if (run) ctx=back?CTX_RUN_SEATED_BACK:CTX_RUN_SEATED_FRONT;
        else if (grab) ctx=back?CTX_HEAD_SEATED_BACK:CTX_HEAD_SEATED_FRONT;
        else ctx=back?CTX_SEATED_BACK:CTX_SEATED_FRONT;
    } else if (b->ground==PRONE) {
        if (run) ctx=CTX_RUN_PRONE;
        else if (grab) ctx=back?CTX_HEAD_PRONE:CTX_LEGS_PRONE;
        else ctx=CTX_PRONE;
    } else {
        if (run) ctx=CTX_RUN_SUPINE;
        else if (grab) ctx=back?CTX_HEAD_SUPINE:CTX_LEGS_SUPINE;
        else ctx=CTX_SUPINE;
    }
    if (grab && run) return;
    MoveId id=wrestler_move(m->config.lineup[i],ctx,special?CMD_SPECIAL:grab?CMD_A:CMD_B);
    if (id && a->momentum>=moves[id].cost && grounded_context(a,b,ctx) &&
        within(a,b,moves[id].reach)) start_aimed_move(a,b,id);
}

static unsigned submission_tick(Match *m,const Input in[])
{
    int i=m->hold.owner;
    Wrestler *a=&m->wrestler[i], *b=&m->wrestler[1-i];
    const Input *def=&in[1-i];
    int ticks=++m->hold.ticks;
    if (def->strike || def->grapple) ++m->hold.escapes;
    float dx=def->x*.011f,dz=def->z*.011f;
    move_to(b,b->x+dx,b->z+dz,m->config.rules);
    move_to(a,a->x+dx,a->z+dz,m->config.rules);
    int *wear=&b->wear[m->hold.target];
    bool ropes=edge(b)>=m->config.rules->boundary-.08f;
    if (ropes || in[i].release || m->hold.escapes>=6 || ticks>=240) {
        m->hold.owner=-1;
        set_move(a,NO_MOVE);
        a->stagger=14;
        b->down=26;
        b->down_duration=44;
        set_cue(b,LOST_GRIP);
        return MATCH_COUNTER;
    }
    if (ticks%20==0) {
        *wear=clamp_int(*wear+6,0,WEAR_LIMIT);
        if (*wear==WEAR_LIMIT && ticks>=60) {
            m->result.winner=i;
            m->result.finish=SUBMISSION;
            m->hold.owner=-1;
            return MATCH_BELL;
        }
        return MATCH_STRIKE;
    }
    return 0;
}

static void whip(Match *m,int i,const Input *in)
{
    Wrestler *a=&m->wrestler[i],*b=&m->wrestler[1-i];
    float dx=in->x,dz=in->z;
    if (fabsf(dx)+fabsf(dz)<.4f) {
        dx=b->x-a->x;
        dz=b->z-a->z;
    }
    float r=m->config.rules->boundary;
    bool diagonal=fabsf(dx)>.38f && fabsf(dz)>.38f;
    float x=diagonal || fabsf(dx)>=fabsf(dz)?copysignf(r,dx):b->x;
    float z=diagonal || fabsf(dz)>fabsf(dx)?copysignf(r,dz):b->z;
    b->vx=x-b->x;
    b->vz=z-b->z;
    b->whip_tier=m->clinch.tier;
    b->state=WHIPPED;
    b->state_ticks=90;
    b->queued=ACTION_NONE;
    m->clinch.owner=-1;
    a->stagger=8;
}

static void travel(Match *m,int i)
{
    Wrestler *w=&m->wrestler[i],*o=&m->wrestler[1-i];
    if (w->state!=WHIPPED && w->state!=RETURNING && w->state!=SELF_RETURN) return;
    float speed=w->state==SELF_RETURN?.072f:.091f;
    float d=hypotf(w->vx,w->vz);
    float u=d>speed?speed/d:1;
    move_to(w,w->x+u*w->vx,w->z+u*w->vz,m->config.rules);
    w->angle=atan2f(w->vz,w->vx);
    w->walk=1;
    w->step+=.32f;
    w->vx*=1-u;
    w->vz*=1-u;
    if (d>speed) return;
    if (w->state!=WHIPPED) {
        w->state=FREE;
        return;
    }
    if (at_pad(m,w)) {
        w->state=CORNERED;
        w->state_ticks=210;
        face(w,o);
        return;
    }
    w->vx=o->x-w->x;
    w->vz=o->z-w->z;
    w->state=RETURNING;
    w->state_ticks=90;
}

static void update_ring(Match *m,int i,const Input *in)
{
    Wrestler *w=&m->wrestler[i];
    if (w->motion_ticks && !--w->motion_ticks) w->motion=NO_MOVE;
    if (w->evasion) --w->evasion;
    if (w->assist_wait) --w->assist_wait;
    if (!w->down) w->ground=SUPINE;
    w->ducking=in->duck && standing(w) && w->zone==MAT && !w->move;
    if (w->state_ticks && !--w->state_ticks) {
        if (w->state==HANGING) w->down=w->down_duration=65;
        w->state=FREE;
    }
    const Move *move=&moves[w->move];
    if (move->position==DIVE_MOVE && w->age<=move->timing.contact) {
        float u=w->age/(float)move->timing.contact;
        w->x=w->launch_x+(w->land_x-w->launch_x)*u;
        w->z=w->launch_z+(w->land_z-w->launch_z)*u;
        float y=w->zone==PERCHED?1.24f:0;
        w->lift=(1-u)*y+1.05f*sinf(3.14159265f*u)-(w->land_zone==FLOOR_ZONE?.80f*u:0);
        if (w->age==move->timing.contact) zone(m,w,w->land_zone);
    }
    if (move->position==POSE_MOVE && w->age==move->timing.contact && !w->evasion)
        w->momentum=clamp_int(w->momentum+7,0,MOMENTUM_LIMIT);
    if (w->state==RETURNING && m->wrestler[1-i].grab_ticks) return;
    if (m->clinch.owner<0 && !w->move) travel(m,i);
}

static void perform(Match *m,int i,MoveContext ctx,MoveCommand cmd)
{
    Wrestler *a=&m->wrestler[i],*b=&m->wrestler[1-i];
    MoveId id=wrestler_move(m->config.lineup[i],ctx,cmd);
    if (!id || a->momentum<moves[id].cost) return;
    const Move *move=&moves[id];
    if (move->position==DIVE_MOVE) {
        float dist=hypotf(b->x-a->x,b->z-a->z);
        if (dist>4.6f || b->zone==PERCHED) return;
        a->launch_x=a->x; a->launch_z=a->z;
        float f=dist>.55f?1-.55f/dist:0;
        a->land_x=a->x+(b->x-a->x)*f;
        a->land_z=a->z+(b->z-a->z)*f;
        a->land_zone=b->zone;
        a->state=FREE;
        face(a,b);
    }
    if (move->position==ASSIST_MOVE) {
        if (a->assist_wait || b->assisting || !within(a,b,move->reach)) return;
        a->assist_wait=420;
    }
    if (ctx==CTX_REBOUND || ctx==CTX_REBOUND_STRONG || ctx==CTX_REBOUND_QUICK || ctx==CTX_TEAM_WHIP) {
        if (!within(a,b,move->reach)) return;
        b->state=CAUGHT;
        b->state_ticks=move->timing.contact+2;
    }
    start_aimed_move(a,b,id);
    a->assisting=move->position==ASSIST_MOVE;
    if (ctx==CTX_RUN && cmd==CMD_L) a->evasion=23;
}

static bool defense(Match *m,int i,const Input *in)
{
    Wrestler *a=&m->wrestler[i],*b=&m->wrestler[1-i];
    const Move *incoming=&moves[b->move];
    if (!match_counter_open(m,i)) return false;
    MoveContext ctx;
    MoveCommand cmd=CMD_L;
    if (b->assisting) ctx=CTX_TEAM_DEFEND;
    else if (incoming->context==CTX_TO_APRON) ctx=CTX_DEFEND_FROM_APRON;
    else if (incoming->context==CTX_FROM_APRON) ctx=CTX_DEFEND_TO_APRON;
    else if (m->clinch.owner==1-i && m->clinch.corner)
        ctx=m->clinch.rear?CTX_DEFEND_CORNER_REAR:CTX_DEFEND_CORNER_FRONT;
    else if (m->clinch.owner==1-i && m->clinch.rear)
        ctx=m->clinch.tier==STRONG_GRAPPLE?CTX_DEFEND_REAR_STRONG:CTX_DEFEND_REAR_QUICK;
    else if (in->counter && incoming->kick) {
        if (!in->strike && !in->grapple && !in->gesture) {
            set_move(b,NO_MOVE);
            b->state=CAUGHT;
            b->state_ticks=26;
            a->queued=ACTION_NONE;
            return true;
        }
        ctx=CTX_CAUGHT_KICK;
        cmd=in->gesture?CMD_SPECIAL:in->grapple?CMD_A:CMD_B;
    } else if (in->counter && (in->strike || in->gesture)) {
        ctx=CTX_DEFEND_PUNCH;
        cmd=in->gesture?CMD_R_SPECIAL:CMD_R_B;
    } else return false;
    if (moves[wrestler_move(m->config.lineup[i],ctx,cmd)].cost>a->momentum) return false;
    if (!try_counter(m,i)) return false;
    a->state=FREE;
    b->state=FREE;
    perform(m,i,ctx,cmd);
    b->stagger=moves[a->move].timing.contact+1;
    return true;
}

// Tap/hold recognition for an apron grab or an incoming rebound.
static void grab_variant(Match *m,int i,MoveContext ctx,const Input *in)
{
    Wrestler *w=&m->wrestler[i];
    if (in->grapple_held && !in->grapple_released && ++w->grab_ticks<12) return;
    MoveCommand cmd=w->grab_ticks>=12?CMD_HOLD_A:CMD_A;
    w->grab_ticks=0;
    perform(m,i,ctx,cmd);
}

static bool situational_action(Match *m,int i,const Input *in,QueuedAction action)
{
    Wrestler *w=&m->wrestler[i], *o=&m->wrestler[1-i];
    bool a=action==ACTION_GRAPPLE, b=action==ACTION_STRIKE || action==ACTION_HEAVY;
    bool ab=action==ACTION_COMBO, special=action==ACTION_FINISH || in->gesture;
    bool dir=in->gesture ? (fabsf(in->x)>.4f || fabsf(in->z)>.4f) : (w->low || w->up || w->side);
    bool edge_in=w->zone==MAT && edge(w)>=m->config.rules->boundary-.22f;
    bool close=within(w,o,1.85f);
    bool apron=w->zone==APRON_EDGE;
    bool to_apron=w->zone==MAT && o->zone==APRON_EDGE;
    bool from_apron=apron && o->zone==MAT;
    bool rebound=o->state==RETURNING && close;
    if (w->state==CORNERED && m->clinch.owner<0 && in->counter && close) {
        w->state=FREE;
        perform(m,i,CTX_DEFEND_CORNER_WHIP,CMD_R);
        return true;
    }
    if (w->state!=FREE && w->state!=SELF_RETURN) return true;
    if (m->clinch.owner>=0) {
        if (m->clinch.owner!=i) return true;
        if (in->whip && w->zone==MAT && o->zone==MAT) {
            whip(m,i,in);
            return true;
        }
        if (in->change) {
            m->clinch.rear=!m->clinch.rear;
            o->angle=w->angle+(m->clinch.rear?0:3.14159265f);
            return true;
        }
        if (in->release) {
            m->clinch.owner=-1;
            o->state=FREE;
            return true;
        }
        return false;
    }
    if (in->cross) {
        w->grab_ticks=0;
        if (w->zone==PERCHED) zone(m,w,MAT);
        else if (at_pad(m,w)) zone(m,w,PERCHED);
        else if (edge_in || w->zone==FLOOR_ZONE) zone(m,w,APRON_EDGE);
        else if (apron) zone(m,w,in->run?FLOOR_ZONE:MAT);
        return true;
    }
    if (in->change && o->down && close && w->zone==o->zone) {
        o->ground=(GroundPose)((o->ground+1)%3);
        o->down=clamp_int(o->down,60,120);
        o->down_duration=o->down+18;
        w->stagger=8;
        return true;
    }
    if (in->change && edge_in) {
        zone(m,w,APRON_EDGE);
        return true;
    }
    if (in->assist && (a || b) && !o->down && close) {
        if (a) perform(m,i,rebound?CTX_TEAM_WHIP:dir?CTX_TEAM_SANDWICH:
                       behind(w,o)?CTX_TEAM_REAR:CTX_TEAM_FRONT,CMD_A);
        else perform(m,i,apron?CTX_TEAM_INSIDE:edge_in?CTX_TEAM_OUTSIDE:CTX_TEAM_ATTACK,CMD_B);
        return true;
    }
    if (o->state==CAUGHT && (a || b || special)) {
        perform(m,i,CTX_CAUGHT_KICK,special?CMD_SPECIAL:a?CMD_A:CMD_B);
        if (w->move) o->state_ticks=moves[w->move].timing.contact+2;
        return true;
    }
    if (rebound) {
        MoveContext ctx=o->whip_tier==STRONG_GRAPPLE?CTX_REBOUND_STRONG:CTX_REBOUND_QUICK;
        if (special) perform(m,i,ctx,CMD_SPECIAL);
        else if (b) perform(m,i,CTX_REBOUND,CMD_B);
        else if (a || w->grab_ticks) grab_variant(m,i,ctx,in);
        return a || b || special || w->grab_ticks;
    }
    if (close && (to_apron || from_apron) && !o->down &&
        (w->grab_ticks || (a && (dir || to_apron)) || (special && (to_apron || dir)))) {
        MoveContext ctx=to_apron?CTX_TO_APRON:CTX_FROM_APRON;
        if (special) perform(m,i,ctx,CMD_SPECIAL);
        else grab_variant(m,i,ctx,in);
        return true;
    }
    w->grab_ticks=0;
    if (w->zone==PERCHED) {
        bool outside=o->zone==FLOOR_ZONE;
        if (a) perform(m,i,CTX_TOP,CMD_A);
        else if (special && (w->momentum>=70 || in->finish) && !outside)
            perform(m,i,o->down?CTX_TOP_DOWN:CTX_TOP_STANDING,CMD_SPECIAL);
        else if (in->gesture) perform(m,i,CTX_TOP,CMD_STICK);
        else if (b) perform(m,i,o->down?(outside?CTX_TOP_DOWN_OUTSIDE:CTX_TOP_DOWN):
                            (outside?CTX_TOP_STANDING_OUTSIDE:CTX_TOP_STANDING),CMD_B);
        return true;
    }
    if (apron) {
        bool out=o->zone==FLOOR_ZONE;
        if (b) perform(m,i,out?CTX_APRON_OUT:CTX_APRON_IN,CMD_B);
        else if (a && out) perform(m,i,CTX_APRON_OUT,in->run?CMD_RUN_A:CMD_A);
        else if (a) perform(m,i,o->down?CTX_APRON_IN_DOWN:CTX_APRON_IN_STANDING,CMD_A);
        else if (special && !out && !o->down && w->momentum>=70)
            perform(m,i,CTX_APRON_IN_STANDING,CMD_SPECIAL);
        else if (in->gesture) perform(m,i,CTX_APRON,CMD_STICK);
        return true;
    }
    if (w->state==SELF_RETURN && b) {
        perform(m,i,CTX_REBOUND_SELF,CMD_B);
        return true;
    }
    if (w->ducking && (b || in->gesture)) {
        perform(m,i,CTX_DUCK,b?CMD_B:CMD_STICK);
        return true;
    }
    if (in->gesture && !o->down) {
        if (edge_in && in->run) perform(m,i,CTX_ROPES_OUT,CMD_RUN_STICK);
        else if (at_pad(m,w)) perform(m,i,CTX_CORNER,CMD_STICK);
        else perform(m,i,CTX_STANDING,w->momentum>=70?CMD_SPECIAL:
                     in->gesture==1?CMD_STICK_UP:in->gesture==2?CMD_STICK_SIDE:CMD_STICK_DOWN);
        return true;
    }
    if ((o->state==CORNERED || o->state==HANGING || at_pad(m,o)) && !o->down && close) {
        if (o->state==HANGING && b) {
            perform(m,i,CTX_INVERTED,in->run?CMD_RUN_B:dir?CMD_DIR_B:CMD_B);
            return true;
        }
        if (b || (ab && in->run)) {
            perform(m,i,CTX_CORNER,ab?CMD_RUN_AB:in->run?CMD_RUN_B:dir?CMD_DIR_B:CMD_B);
            return true;
        }
        if (a) return false;
    }
    if (edge_in && o->zone==FLOOR_ZONE && a && in->run) {
        perform(m,i,CTX_ROPES_OUT,dir?CMD_RUN_DIR_A:CMD_RUN_A);
        return true;
    }
    if (edge_in && b && !o->down) {
        perform(m,i,o->zone==FLOOR_ZONE?CTX_ROPES_OUT:CTX_ROPES_IN,CMD_B);
        return true;
    }
    return w->zone!=o->zone;
}

static void after_hit(Match *m,int i,const Move *move,GroundPose previous)
{
    Wrestler *a=&m->wrestler[i],*b=&m->wrestler[1-i];
    b->state=FREE;
    b->state_ticks=0;
    b->ground=move->position==GROUND_MOVE?previous:move->landing;
    if (b->zone==PERCHED) zone(m,b,MAT);
    if (move->context==CTX_TEAM_OUTSIDE || move->context==CTX_DEFEND_TO_APRON ||
        (b->zone==APRON_EDGE && move->context!=CTX_TO_APRON)) {
        zone(m,b,FLOOR_ZONE);
    } else if (move->context==CTX_TO_APRON || move->context==CTX_TEAM_INSIDE ||
               move->context==CTX_FROM_APRON) {
        zone(m,b,MAT);
        zone(m,a,MAT);
    }
    if (move->invert) {
        b->state=HANGING;
        b->state_ticks=180;
        b->down=b->stagger=b->recoil=0;
    }
    if (move->submission && a->zone==MAT && b->zone==MAT && !a->down && a->move!=NO_MOVE) {
        m->hold.owner=i;
        m->hold.ticks=m->hold.escapes=0;
        m->hold.target=move->effect.target;
    }
}

MoveId match_presentation(FighterModel model,bool winner)
{
    return wrestler_move(model,winner?CTX_WIN:CTX_ENTRY,CMD_STICK);
}

const char *match_state_hint(const Match *m,int i)
{
    const Wrestler *w=&m->wrestler[i];
    if (m->hold.owner>=0) return m->hold.owner==i?"R  Release":"Tap A/B or crawl";
    if (w->state==CORNERED) return "R  Corner counter";
    if (w->state==HANGING) return "Inverted";
    if (w->state==RETURNING) return "Rebound";
    if (w->state==CAUGHT) return "Caught";
    if (w->zone==PERCHED) return "Top rope  A/B";
    if (w->zone==APRON_EDGE) return "Apron  C-Up";
    if (w->zone==FLOOR_ZONE) return "Floor  C-Up";
    if (w->ground==SEATED && w->down) return "Seated";
    if (w->ground==PRONE && w->down) return "Face down";
    return NULL;
}
