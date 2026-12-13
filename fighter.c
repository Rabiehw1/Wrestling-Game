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

static float fall_amount(const Wrestler *w, FighterAction action)
{
    if (action==PINNED) return 1;
    if (action!=IN_RING || !w->down) return 0;
    return ease(fminf((w->down_duration-w->down)/10.0f,w->down/18.0f));
}

static Targets neutral_targets(const Wrestler *w, FighterDirection direction, int side)
{
    const bool entrance=direction.action==WALK_ON;
    const float walking=entrance?1:w->walk;
    const float step=sinf(w->step)*side*walking;
    const float swing=cosf(w->step)*side*walking;
    const float leg_wear=direction.action==IN_RING?w->wear[LEGS]/(float)WEAR_LIMIT:0;
    const float arm_wear=direction.action==IN_RING?w->wear[ARMS]/(float)WEAR_LIMIT:0;
    const float stride=side>0?1-.58f*leg_wear:1;
    const float foot=clampf(swing,0,1)*.127f*stride;
    const float breath=sinf(direction.time*4.1f+side*.44f)*.012f;
    return (Targets){
        .wrist=entrance?v3(.137f-step*.152f,1.04f+breath,side*.358f)
                        :v3(.309f-step*.081f,1.19f+breath-side*.034f-(side>0?.24f*arm_wear:0),side*.305f),
        .elbow_hint=v3(-.050f,1.118f,side*.509f),
        .ankle=v3(side*.122f+step*.216f*stride,.145f+foot,side*.225f),
        .knee_hint=v3(.360f+step*.102f*stride,.503f,side*.216f),
        .toe_angle=foot*(step>=0?.73f:-.79f),
    };
}

static float hit_progress(const Wrestler *w)
{
    if (w->move==NO_MOVE) return 0;
    const MoveTiming ticks=moves[w->move].timing;
    if (!ticks.contact) return ease(1-w->age/(float)ticks.duration);
    if (w->age<=ticks.contact) return .12f+.88f*ease(w->age/(float)ticks.contact);
    return ease((ticks.duration-w->age)/(float)(ticks.duration-ticks.contact));
}

static Targets attack_targets(Targets t, const Wrestler *w, int side, float hit)
{
    if (w->move==NO_MOVE && !w->charge) return t;
    const MoveAnimation anim=w->charge?ANIM_REACH:moves[w->move].animation;
    V3 hand=v3(.619f,1.415f,side*.214f), elbow=v3(.238f,1.324f,side*.465f);
    switch (anim) {
    case ANIM_JAB:
    case ANIM_AUTHORED_JAB:
        if (side<0) return t;
        break;
    case ANIM_ELBOW:
        if (side<0) return t;
        hand=v3(.432f,1.50f,-.18f);
        elbow=v3(.48f,1.42f,.04f);
        break;
    case ANIM_REACH:
        if (w->charge) hit=.62f+.25f*w->charge/match_hold_ticks(w);
        hand=v3(.50f,1.31f,side*.33f);
        break;
    case ANIM_ARM:
        hand=v3(.55f,1.19f,side*.31f+.16f);
        elbow=v3(.20f,1.30f,side*.53f);
        break;
    case ANIM_SWEEP:
        hand=v3(.46f,1.06f,side*.28f);
        if (side>0) {
            t.ankle=vadd(t.ankle,v3(.42f*hit,.11f*hit,-.28f*hit));
            t.toe_angle=-.45f*hit;
        }
        break;
    case ANIM_SNAP:
        hand=v3(.53f,1.14f,side*.27f);
        break;
    case ANIM_SLAM:
    case ANIM_FURNACE: {
        const float windup=w->age/(float)moves[w->move].timing.contact;
        const float lift=windup<1?sinf(windup*pi)*.62f:0;
        hand=v3(.51f,1.08f+lift,side*.40f);
        elbow=v3(.24f,1.10f+lift,side*.62f);
        break;
    }
    case ANIM_BREAKER:
        hand=side>0?v3(.56f,1.54f,-.24f):v3(.21f,1.21f,-.4f);
        elbow=v3(.39f,1.53f,side*.44f);
        break;
    case ANIM_LIGHTNING:
        hand=v3(.20f,1.26f,side*.28f);
        t.ankle.x+=side*.18f*hit;
        break;
    case ANIM_COUNTER:
        hand=v3(.43f,1.50f,-side*.18f);
        elbow=v3(.27f,1.45f,side*.40f);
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
    case CELEBRATE:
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
        const float wrap=ease(d.phase);
        t.elbow_hint=vmix(t.elbow_hint,v3(.126f,1.18f,side*.614f),wrap);
        t.wrist=vmix(t.wrist,v3(offense?.567f:.459f,1.332f+side*.079f,side*.241f),wrap);
        t.ankle.x+=side*.061f;
        if (offense) t=attack_targets(t,w,side,hit);
        break;
    }
    case PIN_COVER:
        t.wrist=v3(.456f,.979f,side*.307f);
        t.elbow_hint=v3(.277f,.995f,side*.546f);
        t.ankle=v3(-.127f,.194f,side*.350f);
        t.knee_hint=v3(.477f,.227f,side*.355f);
        t.toe_angle=-.48f;
        break;
    case PINNED:
        t.wrist=v3(.079f,1.039f,side*.659f);
        t.elbow_hint=v3(.207f,1.093f,side*.672f);
        t.ankle=v3(-.021f,.166f,side*.283f);
        break;
    case IN_RING:
        if (w->move!=NO_MOVE || w->charge) t=attack_targets(t,w,side,hit);
        else if (w->stagger || w->down)
            t.wrist=vmix(t.wrist,v3(.062f,1.123f,side*.543f),.72f);
        break;
    }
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
                  d.action==ATLAS_STOMP || d.action==SHOWBOAT || d.action==CELEBRATE,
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
        pose.lean=.14f+.13f*d.phase;
        pose.pelvis_drop=.066f*d.phase;
        pose.twist=(d.action==CLINCH_ATTACK?.08f:-.16f)*d.phase;
        if (d.action==CLINCH_ATTACK && w->move!=NO_MOVE) {
            pose.lean+=.24f*hit;
            pose.twist-=.39f*hit;
        }
        break;
    case PIN_COVER:
        pose.lean=1.04f;
        pose.pelvis_drop=.425f;
        pose.head_turn=.20f;
        break;
    case IN_RING: {
        const MoveAnimation anim=moves[w->move].animation;
        pose.pelvis_drop+=fmaxf(0,stride)*w->wear[LEGS]*.0010f;
        if (w->move!=NO_MOVE) {
            pose.lean+=.18f*hit;
            pose.twist-=.34f*hit;
            pose.head_turn=.17f*hit;
            if (anim==ANIM_BREAKER) pose.twist-=.74f*hit;
            if (anim==ANIM_FURNACE || anim==ANIM_LIGHTNING) {
                pose.pelvis_drop+=.19f*hit;
                pose.lean+=.26f*hit;
            }
            if (anim==ANIM_COUNTER) pose.lean-=.42f*hit;
        } else if (w->charge) {
            pose.lean+=.19f;
            pose.pelvis_drop+=.055f;
        } else if (w->stagger || w->down) {
            pose.lean=-.27f*ease((w->stagger+w->down)/10.0f);
        }
        break;
    }
    case WALK_ON:
    case PINNED:
    case SHOWBOAT:
    case CELEBRATE:
        break;
    }
    const float fallen=fall_amount(w,d.action);
    pose.fall=-1.52f*fallen;
    if (d.action==IN_RING && w->ground==PRONE) pose.fall=-pose.fall;
    if (d.action==IN_RING && w->ground==SEATED) {
        pose.fall=-.14f*fallen;
        pose.pelvis_drop=.68f*fallen;
    }
    if (w->state==HANGING) pose.fall=3.04f;
    if (w->ducking || w->zone==PERCHED) {
        pose.pelvis_drop+=.25f;
        pose.lean+=.45f;
    }
    if (w->evasion) pose.lean+=.9f;
    if (moves[w->move].position==DIVE_MOVE) pose.lean+=1.05f*hit;
    if (d.action==IN_RING && moves[w->move].position==GROUND_MOVE) {
        pose.pelvis_drop+=.39f*hit;
        pose.lean+=.85f*hit;
    }
    pose.lean*=1-fallen;
    if (w->ground!=SEATED) pose.pelvis_drop*=1-fallen;
    const float reach=atlas?1.031f:1;
    for (int i=0;i<2;++i) {
        const int side=2*i-1;
        Targets t=targets(w,d,side,hit);
        if (w->ground==SEATED && fallen>0)
            t.ankle=vmix(t.ankle,v3(.72f,.11f,side*.21f),fallen);
        if (moves[w->move].position==POSE_MOVE && !w->evasion && d.action==IN_RING) {
            float height=1.78f+.16f*sinf(d.time*7+side);
            t.wrist=vmix(t.wrist,v3(.23f,height,side*.57f),hit);
            t.elbow_hint=v3(.18f,1.48f,side*.7f);
        }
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

static void shadow(float x, float z, float facing, float fall, bool atlas)
{
    const float width=atlas?.48f:.42f;
    const float length=.48f+fall*.57f;
    const V3 front=v3(cosf(facing),0,sinf(facing)), across=v3(-sinf(facing),0,cosf(facing));
    const V3 center=vsub(v3(x,.014f,z),vmul(front,fall*.71f));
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
    if (d.action==SHOWBOAT || d.action==CELEBRATE) {
        *phase=d.phase;
        return RELAMPAGO_VICTORY;
    }
    const Move *move=&moves[w->move];
    if (d.action==CLINCH_ATTACK && move->animation==ANIM_SNAP) {
        *phase=w->age/(float)move->timing.duration;
        return RELAMPAGO_CLINCH;
    }
    if (d.action!=IN_RING) return RELAMPAGO_PROCEDURAL;
    if (w->move==FLASH_JAB || w->move==LIGHTNING_JAB) {
        const int start=w->move==LIGHTNING_JAB?move->timing.contact-9:0;
        if (w->age<start) return RELAMPAGO_PROCEDURAL;
        const float apex=.52f;
        // Put the supplied Jab clip at full fist extension on the contact tick.
        if (w->age<=move->timing.contact)
            *phase=apex*(w->age-start)/(move->timing.contact-start);
        else
            *phase=apex+(1-apex)*(w->age-move->timing.contact)/
                        (move->timing.duration-move->timing.contact);
        return RELAMPAGO_JAB;
    }
    if (w->recoil) {
        *phase=clampf(1-w->recoil/42.0f,0,1);
        return RELAMPAGO_RECOIL;
    }
    if (!w->down && !w->stagger && !w->charge && !w->ducking && w->state==FREE && w->zone!=PERCHED && w->move==NO_MOVE &&
        w->walk<.07f && w->wear[ARMS]<20 && w->wear[LEGS]<20) {
        *phase=fmodf(d.time,2.29f)/2.29f;
        return RELAMPAGO_GUARD;
    }
    return RELAMPAGO_PROCEDURAL;
}

void fighter_draw(const Wrestler *w, FighterModel model, FighterDirection direction)
{
    const bool atlas=model==ATLAS_MODEL;
    const FighterPose pose=build_pose(w,direction,atlas);
    const float fall=fminf(1,fabsf(pose.fall)/1.52f);
    if (direction.lift>=0) shadow(w->x,w->z,w->angle+(pose.fall>0?pi:0),fall,atlas);
    const V3 origin=v3(w->x,direction.lift+(w->state==HANGING?1.99f:fall*.245f),w->z);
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

void referee_draw(float x, float z, float time, int count)
{
    const bool kneeling=count>=0;
    const float tap=kneeling?ease(.5f+.5f*sinf(count*.22f)):0;
    FighterPose pose={.pelvis_drop=kneeling?.38f:.057f,.lean=kneeling?.48f:.11f};
    for (int i=0;i<2;++i) {
        const int side=2*i-1;
        FighterSide *limb=&pose.sides[i];
        limb->shoulder=v3(0,1.405f,side*.325f);
        limb->wrist=kneeling?v3(.470f,.966f+tap*.384f,i*.43f-.214f)
                            :v3(.183f,.912f+.019f*sinf(time*6+side),side*.35f);
        limb->elbow=joint(limb->shoulder,&limb->wrist,v3(.120f,1.109f,side*.530f),.310f,.271f);
        limb->hip=v3(-.011f,.895f-pose.pelvis_drop,side*.159f);
        limb->ankle=v3(kneeling?-.10f:side*.067f,kneeling?.184f:.145f,side*.208f);
        limb->knee=joint(limb->hip,&limb->ankle,v3(.360f,.30f,side*.25f),.415f,.406f);
        limb->toe_angle=kneeling?-.40f:0;
    }
    fighter_mesh_draw(REFEREE_MODEL,v3(x,0,z),2.0f,&pose);
}
// Match contact and the recorded impact must coincide even for native moves
// with shorter startup and recovery times.
static float pair_time(const Wrestler *w)
{
    const MoveTiming t=moves[w->move].timing;
    const float last=pair_defs[w->playing].frames-1;
    float hit=t.contact*.4f;
    switch (w->playing) {
    case PAIR_HighArc: hit=70; break;
    case PAIR_ThunderFall: hit=57; break;
    case PAIR_HipToss: hit=25; break;
    case PAIR_BackDrop: hit=37; break;
    default: break;
    }
    if (w->age<=t.contact) return hit*w->age/t.contact;
    return hit+(last-hit)*(w->age-t.contact)/(t.duration-t.contact);
}

bool recorded_draw(const Match *m,int i)
{
    const Wrestler *w=&m->wrestler[i];
    FighterModel model=m->config.lineup[i];
    if (m->result.winner>=0 || w->zone!=MAT || m->hold.owner>=0) return false;
    int lead=m->pin.cover;
    PairId id=PAIR_NONE;
    float frame=0,angle=0;
    V3 anchor=v3(0,0,0);
    if (lead>=0) {
        const Wrestler *down=&m->wrestler[1-lead];
        id=PAIR_CountHold;
        angle=down->angle+pi;
        anchor=v3(down->x,0,down->z);
        const int count=m->config.rules->count_ticks;
        if (m->pin.ticks<count) {
            id=PAIR_Cover;
            frame=(pair_defs[id].frames-1)*m->pin.ticks/(float)count;
            if (i==lead) {
                // Enter the cover from the attacker's actual position.
                const float approach=1-ease(m->pin.ticks/(float)count*1.5f);
                float c=cosf(angle),s=sinf(angle);
                anchor.x+=(w->x-down->x-.426f*c+.854f*s)*approach;
                anchor.z+=(w->z-down->z-.426f*s-.854f*c)*approach;
            }
        } else frame=30.0f*(m->pin.ticks%count)/count;
    } else {
        for (int j=0;j<2;++j) {
            const Wrestler *a=&m->wrestler[j];
            if (!a->playing) continue;
            lead=j;
            id=a->playing;
            angle=a->stage_angle;
            anchor=v3(a->stage_x,0,a->stage_z);
            frame=pair_time(a);
            break;
        }
        if (!id && m->clinch.owner<0) {
            for (int j=0;j<2;++j) {
                const Wrestler *a=&m->wrestler[j], *b=&m->wrestler[1-j];
                if ((a->move!=QUICK_TIE_UP && a->move!=STRONG_TIE_UP) ||
                    b->move || b->walk>.12f || b->state!=FREE || !match_attack_reaches(m,j)) continue;
                angle=atan2f(b->z-a->z,b->x-a->x);
                if (cosf(angle-b->angle)>.35f) continue;
                lead=j;
                id=a->move==QUICK_TIE_UP?PAIR_QuickTie:PAIR_PowerTie;
                frame=(pair_defs[id].frames-1)*a->age/(float)moves[a->move].timing.contact;
                anchor=v3((a->x+b->x)*.5f,0,(a->z+b->z)*.5f);
                break;
            }
        }
        if (!id && m->clinch.owner>=0 && !m->clinch.rear && !m->clinch.corner &&
            !m->wrestler[m->clinch.owner].move) {
            lead=m->clinch.owner;
            const Wrestler *a=&m->wrestler[lead], *b=&m->wrestler[1-lead];
            angle=atan2f(b->z-a->z,b->x-a->x);
            anchor=v3((a->x+b->x)*.5f,0,(a->z+b->z)*.5f);
            id=PAIR_TiePressure;
            frame=(m->frames%90)*.4f;
        }
        if (!id && w->down && w->landed && w->ground!=SEATED) {
            lead=i;
            id=w->ground==PRONE?PAIR_ProneRise:PAIR_BackRise;
            angle=w->angle+(w->ground==PRONE?pi:0);
            anchor=v3(w->x,0,w->z);
            frame=36*clampf(1-w->down/48.0f,0,1);
        }
    }
    if (!id) return false;
    V3 pelvis=recorded_mesh_draw(model,id,i!=lead,frame,anchor,angle);
    shadow(pelvis.x,pelvis.z,angle,0,model==ATLAS_MODEL);
    return true;
}
