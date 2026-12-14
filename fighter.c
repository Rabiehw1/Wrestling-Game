#include "fighter.h"
#include "fighter_mesh.h"

static const float pi = 3.14159265f;

typedef struct {
    V3 wrist, elbow_hint, ankle, knee_hint;
    float toe_angle;
} Targets;

static float ease(float time)
{
    const float t=clampf(time,0,1);
    return t*t*(3-2*t);
}

/* Place the elbow or knee between its endpoints at fixed bone lengths.
 * The hint chooses the bend direction, including when the hand reaches. */
static V3 joint(V3 root, V3 *tip, V3 hint, float upper, float lower)
{
    const V3 delta=vsub(*tip,root);
    const float reached=sqrtf(fmaxf(vdot(delta,delta),.000001f));
    const V3 axis=vmul(delta,1/reached);
    const float length=clampf(reached,fabsf(upper-lower)+.004f,upper+lower-.004f);
    const V3 guide=vsub(hint,root);
    V3 plane=vsub(guide,vmul(axis,vdot(axis,guide)));
    if (vdot(plane,plane)<.00001f) {
        const V3 safe=fabsf(axis.x)<.8f ? v3(1,0,0) : v3(0,0,1);
        plane=vsub(safe,vmul(axis,vdot(axis,safe)));
    }
    const float along=(upper*upper-lower*lower+length*length)/(2*length);
    const float out=sqrtf(fmaxf(0,upper*upper-along*along));
    *tip=vadd(root,vmul(axis,length));
    return vadd(root,vadd(vmul(axis,along),vmul(vnorm(plane),out)));
}

static Targets neutral_targets(const Wrestler *w, FighterDirection direction, int side)
{
    const bool entrance=direction.action==WALK_ON;
    const float walking=entrance?1:w->walk;
    const float step=sinf(w->step)*side*walking;
    const float swing=cosf(w->step)*side*walking;
    const float foot=clampf(swing,0,1)*.127f;
    const float breath=sinf(direction.time*4.1f+side*.44f)*.012f;
    return (Targets){
        .wrist=entrance?v3(.137f-step*.152f,1.04f+breath,side*.358f)
                        :v3(.309f-step*.081f,1.19f+breath-side*.034f,side*.305f),
        .elbow_hint=v3(-.050f,1.118f,side*.509f),
        .ankle=v3(side*.122f+step*.216f,.145f+foot,side*.225f),
        .knee_hint=v3(.360f+step*.102f,.503f,side*.216f),
        .toe_angle=foot*(step>=0?.73f:-.79f),
    };
}

static float hit_progress(const Wrestler *w)
{
    if (w->move==NO_MOVE) return 0;
    const MoveTiming ticks=moves[w->move].timing;
    if (w->age<=ticks.contact) return .12f+.88f*ease(w->age/(float)ticks.contact);
    return ease((ticks.duration-w->age)/(float)(ticks.duration-ticks.contact));
}

static Targets attack_targets(Targets t, const Wrestler *w, int side, float hit)
{
    if (w->move==NO_MOVE) return t;
    const MoveAnimation anim=moves[w->move].animation;
    V3 hand=v3(.61f,1.515f,side*.215f), elbow=v3(.238f,1.36f,side*.455f);
    switch (anim) {
    case ANIM_JAB:
        if (side<0) return t;
        break;
    case ANIM_REACH:
        hand=v3(.555f,1.39f,side*.31f);
        break;
    case ANIM_ARM:
        hand=v3(.55f,1.19f,side*.31f+.16f);
        elbow=v3(.20f,1.30f,side*.53f);
        break;
    case ANIM_RECORDED:
        return t;
    case ANIM_SNAP:
        hand=v3(.53f,1.14f,side*.27f);
        break;
    case ANIM_BREAKER:
        hand=side>0?v3(.56f,1.54f,-.24f):v3(.21f,1.21f,-.4f);
        elbow=v3(.39f,1.53f,side*.44f);
        break;
    case ANIM_LIGHTNING:
        if (side<0) return t;
        hand=v3(.586f,1.49f,.12f);
        break;
    }
    t.wrist=vmix(t.wrist,hand,hit);
    t.elbow_hint=vmix(t.elbow_hint,elbow,hit);
    return t;
}

static Targets targets(const Wrestler *w, FighterDirection d, int side, float hit)
{
    Targets t=neutral_targets(w,d,side);
    switch (d.action) {
    case WALK_ON:
    case SHOWBOAT:
        break;
    case STEP_IN: {
        const float duck=sinf(d.phase*pi);
        const float leading=side>0?1:.45f;
        t.wrist=vmix(t.wrist,v3(.41f,1.34f,side*.46f),duck);
        t.elbow_hint=v3(.010f,1.094f,side*.62f);
        t.ankle=vadd(t.ankle,v3(leading*.31f,leading*.28f,0));
        t.toe_angle=-.32f*duck;
        break;
    }
    case VOLT_SALUTE: {
        const float push=ease(d.phase);
        const float pump=sinf(d.time*5.6f+side*.18f)*.023f;
        t.wrist=vmix(t.wrist,v3(.153f,1.923f+pump,side*.430f),push);
        t.elbow_hint=vmix(t.elbow_hint,v3(-.060f,1.548f,side*.745f),push);
        break;
    }
    case ATLAS_STOMP: {
        if (side>0) {
            const float raise=ease(d.phase);
            t.wrist=vmix(t.wrist,v3(.144f,2.00f,.510f),raise);
            t.elbow_hint=vmix(t.elbow_hint,v3(-.127f,1.584f,.649f),raise);
        } else {
            t.wrist=v3(.353f,1.211f,-.214f);
        }
        t.ankle.z+=side*.054f;
        break;
    }
    case CLINCH_ATTACK:
    case CLINCH_RECEIVE: {
        const bool offense=d.action==CLINCH_ATTACK;
        t.elbow_hint=v3(.126f,1.18f,side*.614f);
        if (d.rear) {
            t.wrist=offense?v3(.57f,1.11f,side*.19f):v3(.20f,1.15f,side*.32f);
        } else {
            t.wrist=v3(offense?.567f:.459f,1.332f+side*.079f,side*.241f);
        }
        t.ankle.x+=side*.061f;
        if (offense) t=attack_targets(t,w,side,hit);
        break;
    }
    case IN_RING:
        t=attack_targets(t,w,side,hit);
        break;
    }
    if (w->recoil)
        t.wrist=vmix(t.wrist,v3(.062f,1.123f,side*.543f),ease(w->recoil/(float)RECOIL_TICKS));
    return t;
}

static FighterPose build_pose(const Wrestler *w, FighterDirection d, bool atlas)
{
    const float stride=w->walk*sinf(w->step);
    const float hit=hit_progress(w);
    FighterPose pose={
        .lean=.072f+.09f*w->walk,
        .twist=.11f*stride,
        .head_turn=-.07f*stride,
        .pelvis_drop=.012f+.008f*sinf(d.time*4.1f),
        .entrance=d.action==WALK_ON || d.action==STEP_IN || d.action==VOLT_SALUTE ||
                  d.action==ATLAS_STOMP || d.action==SHOWBOAT,
    };
    switch (d.action) {
    case STEP_IN:
        pose.lean=.88f*sinf(d.phase*pi);
        pose.pelvis_drop=.07f*sinf(d.phase*pi);
        break;
    case VOLT_SALUTE:
        pose.lean=-.082f*d.phase;
        pose.head_turn=.25f*sinf((d.time-8)*1.3f);
        break;
    case ATLAS_STOMP:
        pose.lean=.17f*d.phase;
        pose.twist=-.19f*d.phase;
        pose.head_turn=.20f*d.phase;
        break;
    case CLINCH_ATTACK:
    case CLINCH_RECEIVE:
        pose.lean=d.rear?.16f:.27f;
        pose.pelvis_drop=.066f;
        pose.twist=(d.action==CLINCH_ATTACK?.08f:-.16f);
        if (d.action==CLINCH_ATTACK && w->move!=NO_MOVE) {
            pose.lean+=.14f*hit;
            pose.twist-=.39f*hit;
        }
        break;
    case IN_RING:
        if (w->move==PUNCH) {
            pose.lean+=.14f*hit;
            pose.twist-=.34f*hit;
            pose.head_turn=.17f*hit;
        } else if (w->move==GRAB) {
            pose.lean+=.23f*hit;
            pose.pelvis_drop+=.045f*hit;
        }
        break;
    case WALK_ON:
    case SHOWBOAT:
        break;
    }
    if (w->recoil) {
        const float recoil=ease(w->recoil/(float)RECOIL_TICKS);
        pose.lean-=.38f*recoil;
        pose.head_turn+=.34f*recoil;
    }
    const float seated=w->landing==SEATED?ease(w->rise/(float)RISE_TICKS):0;
    pose.pelvis_drop+=.68f*seated;
    const float reach=atlas?1.031f:1;
    for (int i=0;i<2;++i) {
        const int side=2*i-1;
        Targets t=targets(w,d,side,hit);
        if (seated>0)
            t.ankle=vmix(t.ankle,v3(.72f,.11f,side*.21f),seated);
        FighterSide *limb=&pose.sides[i];
        limb->shoulder=v3(-.012f,1.405f,side*.337f);
        limb->wrist=t.wrist;
        limb->elbow=joint(limb->shoulder,&limb->wrist,t.elbow_hint,.325f*reach,.279f*reach);
        limb->hip=v3(-.021f,.904f-pose.pelvis_drop,side*.159f);
        limb->ankle=t.ankle;
        limb->knee=joint(limb->hip,&limb->ankle,t.knee_hint,.406f,.395f);
        limb->toe_angle=t.toe_angle;
    }
    return pose;
}

static void shadow(float x, float z, float facing, bool atlas)
{
    const float width=atlas?.48f:.42f;
    const float length=.48f;
    const V3 front=v3(cosf(facing),0,sinf(facing)), across=v3(-sinf(facing),0,cosf(facing));
    const V3 center=v3(x,.014f,z);
    const color_t color=RGBA32(91,99,118,255);
    V3 previous=vadd(center,vmul(front,length));
    for (int i=1; i<=10; ++i) {
        const float angle=2*pi*i/10;
        const V3 next=vadd(center,vadd(vmul(front,length*cosf(angle)),vmul(across,width*sinf(angle))));
        scene_face(center,previous,next,color);
        previous=next;
    }
}

static RelampagoClip relampago_action(const Wrestler *w, FighterDirection d, float *phase)
{
    if (d.action==SHOWBOAT) {
        *phase=d.phase;
        return RELAMPAGO_VICTORY;
    }
    if (d.action!=IN_RING) return RELAMPAGO_PROCEDURAL;
    if (w->move==PUNCH) {
        const MoveTiming timing=moves[PUNCH].timing;
        const float apex=.52f;
        if (w->age<=timing.contact)
            *phase=apex*w->age/timing.contact;
        else
            *phase=apex+(1-apex)*(w->age-timing.contact)/(timing.duration-timing.contact);
        return RELAMPAGO_JAB;
    }
    if (w->recoil) {
        *phase=1-w->recoil/(float)RECOIL_TICKS;
        return RELAMPAGO_RECOIL;
    }
    if (!w->rise && w->move==NO_MOVE && w->walk<.07f) {
        *phase=fmodf(d.time,2.29f)/2.29f;
        return RELAMPAGO_GUARD;
    }
    return RELAMPAGO_PROCEDURAL;
}

void fighter_draw(const Wrestler *w, FighterModel model, FighterDirection direction)
{
    const bool atlas=model==ATLAS_MODEL;
    const FighterPose pose=build_pose(w,direction,atlas);
    if (direction.lift>=0) shadow(w->x,w->z,w->angle,atlas);
    const V3 origin=v3(w->x,direction.lift,w->z);
    if (model==BLAZE_MODEL || model==THUNDER_MODEL) {
        kit_mesh_draw(model,origin,w->angle,&pose);
    } else if (model==RELAMPAGO_MODEL) {
        float phase=0;
        const RelampagoClip clip=relampago_action(w,direction,&phase);
        relampago_mesh_draw(origin,w->angle,&pose,clip,phase);
    } else {
        fighter_mesh_draw(model,origin,w->angle,&pose);
    }
}

// Play both roles from the same origin and put the impact on the sound tick.
static float pair_time(const Wrestler *lead)
{
    const Move *move=&moves[lead->move];
    const MoveTiming t=move->timing;
    float last=pair_defs[move->pair].frames-1;
    float hit=t.contact*.4f;
    switch (move->pair) {
    case PAIR_HighArc: hit=70; break;
    case PAIR_ThunderFall: hit=57; break;
    case PAIR_HipToss: hit=25; break;
    case PAIR_BackDrop: hit=37; break;
    case PAIR_Cradle: hit=23; last=24; break;
    default: break;
    }
    if (lead->age<=t.contact) return hit*lead->age/t.contact;
    return hit+(last-hit)*(lead->age-t.contact)/(t.duration-t.contact);
}

bool recorded_draw(const Match *m,int player)
{
    const FighterModel model=m->lineup[player];
    const Wrestler *w=&m->wrestler[player];
    const Clinch *g=&m->clinch;
    V3 pelvis;
    if (g->owner>=0) {
        const Wrestler *lead=&m->wrestler[g->owner];
        const PairId id=moves[lead->move].pair;
        const bool receiving=player!=g->owner;
        if (id!=PAIR_NONE) {
            const V3 origin=v3(g->stage_x,0,g->stage_z);
            pelvis=recorded_mesh_draw(model,id,receiving,pair_time(lead),origin,g->angle);
        } else if (!g->rear && lead->move==NO_MOVE) {
            const Wrestler *other=&m->wrestler[1-g->owner];
            const V3 origin=v3((lead->x+other->x)*.5f,0,(lead->z+other->z)*.5f);
            const float frame=(g->elapsed%90)*.4f;
            pelvis=recorded_mesh_draw(model,PAIR_TiePressure,receiving,frame,origin,lead->angle);
        } else return false;
    } else if (w->rise && w->landing!=SEATED) {
        const bool prone=w->landing==FACE_DOWN;
        const PairId id=prone?PAIR_ProneRise:PAIR_BackRise;
        const float frame=(pair_defs[id].frames-1)*(1-w->rise/(float)RISE_TICKS);
        pelvis=recorded_mesh_draw(model,id,0,frame,v3(w->x,0,w->z),w->angle+(prone?pi:0));
    } else return false;
    shadow(pelvis.x,pelvis.z,w->angle,model==ATLAS_MODEL);
    return true;
}
