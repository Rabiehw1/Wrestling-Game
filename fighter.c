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
    if (action!=IN_RING || w->recovery==0 || w->recoil) return 0;
    if (w->recovery>43) return ease((63-w->recovery)/13.0f);
    return ease((w->recovery-11)/19.0f);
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
    const float frames = w->move==GRAPPLE_MOVE?28:16;
    const float progress = clampf(1-w->swing/frames,0,1);
    return progress<.26f?ease(progress/.26f):ease((1-progress)/.74f);
}

static Targets targets(const Wrestler *w, FighterDirection d, int side)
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
        if (w->swing>0 && (w->move==GRAPPLE_MOVE || side==1)) {
            const float hit=hit_progress(w);
            t.wrist=vmix(t.wrist,v3(.619f,1.415f,side*.214f),hit);
            t.elbow_hint=vmix(t.elbow_hint,v3(.238f,1.324f,side*.465f),hit);
        } else if (w->recovery>0) {
            t.wrist=vmix(t.wrist,v3(.062f,1.123f,side*.543f),.72f);
        }
        break;
    }
    return t;
}

static FighterPose build_pose(const Wrestler *w, FighterDirection d, bool atlas)
{
    const float stride=w->walk*sinf(w->step);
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
        break;
    case PIN_COVER:
        pose.lean=1.04f;
        pose.pelvis_drop=.425f;
        pose.head_turn=.20f;
        break;
    case IN_RING:
        if (w->swing>0) {
            const float hit=hit_progress(w);
            pose.lean+=.15f*hit;
            pose.twist-=.34f*hit;
            pose.head_turn=.17f*hit;
        } else if (w->recovery>0) {
            pose.lean=-.27f*ease(w->recovery/10.0f);
        }
        break;
    case WALK_ON:
    case PINNED:
    case SHOWBOAT:
    case CELEBRATE:
        break;
    }
    const float fallen=fall_amount(w,d.action);
    pose.fall=-1.52f*fallen;
    pose.lean*=1-fallen;
    pose.pelvis_drop*=1-fallen;
    const float reach=atlas?1.031f:1;
    for (int i=0;i<2;++i) {
        const int side=2*i-1;
        const Targets t=targets(w,d,side);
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
    if (d.action==CLINCH_ATTACK || (d.action==IN_RING && w->swing && w->move==GRAPPLE_MOVE)) {
        *phase=(28-w->swing)/28.0f;
        return RELAMPAGO_CLINCH;
    }
    if (d.action==IN_RING) {
        if (w->swing && w->move==STRIKE_MOVE) {
            const float elapsed=RELAMPAGO_JAB_TICKS-w->swing;
            const float apex=.52f;
            // Reach the supplied clip's fist extension at the match's hit tick.
            if (elapsed<=RELAMPAGO_JAB_CONTACT_TICK)
                *phase=apex*elapsed/RELAMPAGO_JAB_CONTACT_TICK;
            else
                *phase=apex+(1-apex)*(elapsed-RELAMPAGO_JAB_CONTACT_TICK)/
                            (RELAMPAGO_JAB_TICKS-RELAMPAGO_JAB_CONTACT_TICK);
            return RELAMPAGO_JAB;
        }
        if (w->recoil) {
            *phase=(RELAMPAGO_RECOIL_TICKS-w->recoil)/(float)RELAMPAGO_RECOIL_TICKS;
            return RELAMPAGO_RECOIL;
        }
        if (!w->recovery && w->walk<.07f) {
            *phase=fmodf(d.time,2.29f)/2.29f;
            return RELAMPAGO_GUARD;
        }
    }
    return RELAMPAGO_PROCEDURAL;
}

void fighter_draw(const Wrestler *w, FighterModel model, FighterDirection direction)
{
    const bool atlas=model==ATLAS_MODEL;
    const FighterPose pose=build_pose(w,direction,atlas);
    const float fall=-pose.fall/1.52f;
    if (direction.lift>=0) shadow(w->x,w->z,w->angle,fall,atlas);
    const V3 origin=v3(w->x,direction.lift+fall*.245f,w->z);
    if (model==RELAMPAGO_MODEL) {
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
