#include "motion.h"
#include <assert.h>

_Static_assert(sizeof(MotionFrame) == 160, "Motion bank layout changed");
#include "assets/roster_clips.inc"

static float timed(float last, float impact, MoveTiming timing, int age)
{
    if (age <= timing.contact) return impact * age / timing.contact;
    const float end = (age - timing.contact) / (float)(timing.duration - timing.contact);
    return impact + (last-impact)*end;
}

static bool strong_suplex(const Clinch *grip, const Move *move)
{
    return grip->strong && move->pair == PAIR_VerticalSuplex;
}

// Keep the impact event, camera and release on the same clock as the two tracks.
MoveTiming motion_timing(const Clinch *grip, const Move *move)
{
    MoveTiming timing = move->timing;
    if (strong_suplex(grip,move)) {
        timing.contact += SUPLEX_TRANSFER;
        timing.duration += SUPLEX_TRANSFER;
    }
    return timing;
}

static float pair_frame(const Wrestler *actor)
{
    const Move *move = &moves[actor->move];
    const float last = pair_defs[move->pair].frames - 1;
    float contact = fminf(last, roundf(move->timing.contact * .4f));
    switch (move->pair) {
    case PAIR_HighArc: contact = 70; break;
    case PAIR_ThunderFall: contact = 57; break;
    case PAIR_HipToss: contact = 25; break;
    case PAIR_BackDrop: contact = 37; break;
    case PAIR_Cradle: contact = 23; break;
    default: break;
    }
    return timed(last,contact,move->timing,actor->age);
}

Motion motion_match(const Match *m, int actor)
{
    const FighterModel model = m->lineup[actor];
    const Rig *rig = &rigs[model];
    const Wrestler *w = &m->wrestler[actor];
    const Clinch *g = &m->clinch;
    Motion t = {.origin=v3(w->x,0,w->z), .heading=w->angle, .fade=6};
    if (g->owner >= 0) {
        const Wrestler *lead = &m->wrestler[g->owner];
        const int role = actor == g->owner ? LEAD : RECEIVE;
        if (lead->move != NO_MOVE) {
            const Move *move = &moves[lead->move];
            if (strong_suplex(g,move)) {
                // Matchup-specific grips and the fall are sampled at 60 Hz.
                t.track = rig->strong_suplex[m->lineup[1-actor]][role];
                t.frame = lead->age;
            } else {
                t.track = rig->pair[move->pair][role];
                t.frame = pair_frame(lead);
            }
            t.origin = v3(g->stage_x,0,g->stage_z);
            t.heading = g->angle;
        } else {
            const Wrestler *other = &m->wrestler[1-g->owner];
            HoldId hold = g->rear ? (g->strong ? HOLD_WaistLock : HOLD_RearControl)
                                  : (g->strong ? HOLD_BodyLock : HOLD_CollarTie);
            t.track = rig->clinch[m->lineup[1-actor]][hold][role];
            // The first strong key is the exact last catch pose. Start its
            // clock at promotion, and never loop back through the entry.
            const int change = STRONG_TICKS - moves[GRAB].timing.contact;
            const float start = g->strong ? CINCH_KEY : CATCH_KEY;
            float key = g->strong ? fmaxf(0,g->elapsed-change)*.4f :
                        g->elapsed < change ? start*g->elapsed/change :
                        start+(g->elapsed-change)*.4f;
            t.frame = key < start ? key : start+fmodf(key-start,t.track.count-1-start);
            t.fade = g->strong ? 0 : 8;
            t.origin = v3((lead->x+other->x)*.5f,0,(lead->z+other->z)*.5f);
            t.heading = lead->angle;
        }
    } else if (w->rise) {
        t.track = rig->pair[w->recovery][GET_UP];
        t.frame = (t.track.count-1)*(1-w->rise/(float)RISE_TICKS);
        t.fade = 3;
    } else if (w->recovery && m->wrestler[1-actor].rise) {
        t.track = rig->pair[w->recovery][FOLLOW_THROUGH];
        t.frame = (t.track.count-1)*(1-m->wrestler[1-actor].rise/(float)RISE_TICKS);
        t.fade = 3;
    } else if (w->move==PUNCH || w->move==GRAB) {
        const bool punch = w->move==PUNCH;
        SoloId id = punch ? CLIP_JAB :
                    rear_grip(w,&m->wrestler[1-actor]) ? CLIP_REAR_GRAB : CLIP_GRAB;
        t.track = rig->solo[id];
        const float contact = punch && model==RELAMPAGO_MODEL ? 8 : 4;
        t.frame = timed(t.track.count-1,contact,moves[w->move].timing,w->age);
        t.fade = 4;
    } else if (w->recoil) {
        t.track = rig->solo[CLIP_RECOIL];
        t.frame = (t.track.count-1)*(1-w->recoil/(float)RECOIL_TICKS);
        t.fade = 2;
    } else if (w->walk>.07f) {
        t.track = rig->solo[CLIP_WALK];
        t.frame = w->step/rig->stride*(t.track.count-1);
    } else {
        t.track = rig->solo[CLIP_GUARD];
        t.frame = fmodf(m->tick*.4f,t.track.count-1);
    }
    return t;
}

unsigned motion_offset(Motion motion, float *fraction)
{
    assert(motion.track.count>=2);
    float frame = clampf(motion.frame,0,motion.track.count-1);
    unsigned index = (unsigned)fminf(frame,motion.track.count-2);
    *fraction = frame-index;
    return motion.track.offset + sizeof(MotionFrame)*index;
}

static Quaternion unpack(const int16_t q[4])
{
    const float unit = 1.f/32767.f;
    return (Quaternion){q[0]*unit,q[1]*unit,q[2]*unit,q[3]*unit};
}

static V3 coordinate(const int16_t point[4])
{
    return vmul(v3(point[0],point[1],point[2]),1.f/4096.f);
}

// Hemisphere-correct interpolation preserves rotation and bone length.
// Blending matrix elements directly can collapse a limb on a half turn.
static Quaternion interpolate(Quaternion a, Quaternion b, float t)
{
    float u = 1-t;
    if (a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w < 0) t = -t;
    float x = u*a.x+t*b.x, y = u*a.y+t*b.y, z = u*a.z+t*b.z, w = u*a.w+t*b.w;
    float k = 1/sqrtf(x*x+y*y+z*z+w*w);
    return (Quaternion){k*x,k*y,k*z,k*w};
}

static Quaternion product(Quaternion a, Quaternion b)
{
    return (Quaternion){
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y + a.y*b.w + a.z*b.x - a.x*b.z,
        a.w*b.z + a.z*b.w + a.x*b.y - a.y*b.x,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
    };
}

static V3 stage(V3 p, V3 base, float c, float s)
{
    return vadd(base,v3(c*p.x-s*p.z,p.y,s*p.x+c*p.z));
}

void motion_sample(MotionPlayer *player, unsigned tick, Motion motion, float t,
                   const MotionFrame samples[2])
{
    const MotionFrame *a = samples, *b = a+1;
    Pose *p = &player->current;
    const bool changed = player->offset!=motion.track.offset ||
                         cosf(motion.heading-player->heading)<.6f;
    if (changed && player->valid) {
        player->from = *p;
        player->stamp = tick;
    }
    const float s = sinf(motion.heading*.5f), c = cosf(motion.heading*.5f);
    for (int j=0; j<JOINTS; ++j)
        p->joint[j] = interpolate(unpack(a->q[j]),unpack(b->q[j]),t);
    p->joint[0] = product((Quaternion){0,-s,0,c},p->joint[0]);
    p->root = stage(vmix(coordinate(a->root),coordinate(b->root),t),motion.origin,c*c-s*s,2*s*c);
    p->pelvis = stage(vmix(coordinate(a->pelvis),coordinate(b->pelvis),t),motion.origin,c*c-s*s,2*s*c);

    const unsigned age = tick-player->stamp;
    if (player->valid && age<motion.fade) {
        float f = (float)age/motion.fade;
        f = f*f*(3-2*f);
        const Pose *from = &player->from;
        for (int j=0; j<JOINTS; ++j)
            p->joint[j] = interpolate(from->joint[j],p->joint[j],f);
        p->root = vmix(from->root,p->root,f);
        p->pelvis = vmix(from->pelvis,p->pelvis,f);
    }
    if (!player->valid) player->stamp = tick-32;
    player->valid = true;
    player->offset = motion.track.offset;
    player->heading = motion.heading;
}

static V3 rotate(const SceneTransform *m, V3 p)
{
    return vadd(vmul(m->x,p.x),vadd(vmul(m->y,p.y),vmul(m->z,p.z)));
}

void motion_skin(const Rig *rig, const Pose *pose, SceneTransform palette[PALETTE])
{
    static const int parent[JOINTS] = {-1,0,1,2,2,4,5,2,7,8,1,10,11,1,13,14,6,9};
    Quaternion rotations[JOINTS];
    for (int j=0; j<JOINTS; ++j) {
        int k = parent[j];
        Quaternion q = j==0 ? pose->joint[j] : product(rotations[k],pose->joint[j]);
        rotations[j] = q;
        float x = q.x, y = q.y, z = q.z, w = q.w;
        SceneTransform *m = &palette[j];
        m->x = v3(1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y));
        m->y = v3(2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x));
        m->z = v3(2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y));
        V3 center = j==0 ? pose->root : j==1 ? pose->pelvis :
                    vadd(palette[k].origin,rotate(&palette[k],rig->bind[j]));
        m->origin = vsub(center,rotate(m,rig->bind[j]));
    }
    // Each distinct two-joint weight pair occupies one Tiny3D matrix slot.
    for (int i=0; i<rig->mix_count; ++i) {
        SkinMix mix = rig->mix[i];
        const SceneTransform *a = &palette[mix.a], *b = &palette[mix.b];
        float t = mix.weight;
        palette[JOINTS+i] = (SceneTransform){vmix(a->origin,b->origin,t),vmix(a->x,b->x,t),
                                            vmix(a->y,b->y,t),vmix(a->z,b->z,t)};
    }
}
