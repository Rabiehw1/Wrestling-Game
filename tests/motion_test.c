// Code and asset-format tests only. No display, ROM, game loop or emulator.
#include "motion.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static FILE *bank;
static long bank_size;
static unsigned frames, clips;

static void read_keys(Motion t, MotionPlayer *p, unsigned tick)
{
    float alpha;
    unsigned offset=motion_offset(t,&alpha);
    uint8_t bytes[2*sizeof(MotionFrame)];
    MotionFrame keys[2];
    assert(offset+sizeof(bytes)<=(unsigned long)bank_size);
    assert(!fseek(bank,offset,SEEK_SET));
    assert(fread(bytes,1,sizeof(bytes),bank)==sizeof(bytes));
    for (unsigned i=0;i<sizeof(bytes);i+=2) {
        uint16_t word=(uint16_t)(bytes[i]*256+bytes[i+1]);
        memcpy((unsigned char *)keys+i,&word,sizeof(word));
    }
    motion_sample(p,tick,t,alpha,keys);
}

static Pose sample(Clip clip, float frame, V3 origin, float heading)
{
    MotionPlayer player={0};
    read_keys((Motion){clip,frame,origin,heading,0},&player,0);
    return player.current;
}

static float distance(V3 a, V3 b)
{
    V3 d=vsub(a,b);
    return sqrtf(vdot(d,d));
}

static V3 pivot(SceneTransform m,V3 rest)
{
    return vadd(m.origin,vadd(vmul(m.x,rest.x),vadd(vmul(m.y,rest.y),vmul(m.z,rest.z))));
}

static void check_clip(const Rig *rig, Clip clip)
{
    assert(clip.count>=2 && !(clip.offset%16));
    ++clips;
    frames+=clip.count;
    for (unsigned i=0;i<clip.count;++i) {
        Pose pose=sample(clip,i,v3(0,0,0),0);
        SceneTransform mat[PALETTE];
        motion_skin(rig,&pose,mat);
        for (int j=0;j<JOINTS;++j) {
            float det=vdot(mat[j].x,vcross(mat[j].y,mat[j].z));
            assert(fabsf(det-1)<.0001f);
            assert(vdot(mat[j].origin,mat[j].origin)<100);
        }
        assert(distance(pivot(mat[1],rig->bind[1]),pose.pelvis)<.00001f);
        assert(distance(pivot(mat[16],rig->bind[16]),pivot(mat[6],rig->bind[16]))<.00001f);
        assert(distance(pivot(mat[17],rig->bind[17]),pivot(mat[9],rig->bind[17]))<.00001f);
        for (int j=0;j<rig->mix_count;++j) {
            SkinMix m=rig->mix[j];
            assert(m.a<JOINTS && m.b<JOINTS && m.weight>0 && m.weight<1);
            V3 pos=v3(.29f,.85f,.36f);
            V3 blended=vmix(pivot(mat[m.a],pos),pivot(mat[m.b],pos),m.weight);
            assert(distance(pivot(mat[JOINTS+j],pos),blended)<.00001f);
        }
    }
}

static void check_join(const Rig *rig,PairId id,int role)
{
    const PairDef *pair=&pair_defs[id];
    Clip action=rig->pair[id][role], rise=rig->pair[id][role==LEAD?FOLLOW_THROUGH:GET_UP];
    assert(rise.count>=2);
    Pose finish=sample(action,action.count-1,v3(0,0,0),0);
    V3 origin=role==LEAD?v3(pair->ax,0,pair->az):v3(pair->bx,0,pair->bz);
    float angle=role==LEAD?atan2f(pair->bz-pair->az,pair->bx-pair->ax):pair->facing;
    Pose start=sample(rise,0,origin,angle);
    SceneTransform before[PALETTE],after[PALETTE];
    motion_skin(rig,&finish,before);
    motion_skin(rig,&start,after);
    for (int i=0;i<JOINTS;++i) {
        assert(distance(before[i].x,after[i].x)<.001f);
        assert(distance(before[i].y,after[i].y)<.001f);
        assert(distance(pivot(before[i],rig->bind[i]),pivot(after[i],rig->bind[i]))<.001f);
    }
}

static void library(void)
{
    for (int model=0;model<ROSTER_COUNT;++model) {
        const Rig *r=&rigs[model];
        assert(r->stride>0 && r->mix_count<=PALETTE-JOINTS);
        for (int i=0;i<SOLO_COUNT;++i)
            if (i!=CLIP_EXCHANGE || r->solo[i].count) check_clip(r,r->solo[i]);
        for (int j=1;j<PAIR_COUNT;++j) {
            for (int role=0;role<2;++role) {
                assert(r->pair[j][role].count==pair_defs[j].frames);
                check_clip(r,r->pair[j][role]);
            }
            if (r->pair[j][GET_UP].count) {
                check_clip(r,r->pair[j][GET_UP]);
                check_clip(r,r->pair[j][FOLLOW_THROUGH]);
                check_join(r,j,RECEIVE);
                check_join(r,j,LEAD);
            }
        }
        for (int move=GRAB+1;move<MOVE_COUNT;++move) {
            PairId id=moves[move].pair;
            assert(id!=PAIR_NONE && id<PAIR_COUNT);
            assert((moves[move].landing!=UPRIGHT)==(r->pair[id][GET_UP].count!=0));
        }
        for (int hand=16;hand<=17;++hand) {
            Clip jab=r->solo[CLIP_JAB];
            Pose guard=sample(r->solo[CLIP_GUARD],0,v3(0,0,0),0);
            Pose punch=sample(jab,model==RELAMPAGO_MODEL?8:4,v3(0,0,0),0);
            assert(fabsf(guard.joint[hand].w-punch.joint[hand].w)>.025f);
        }
    }
    assert(frames*sizeof(MotionFrame)==(unsigned long)bank_size);
    assert(rigs[BLAZE_MODEL].solo[CLIP_EXCHANGE].count==720);
    assert(rigs[BLAZE_MODEL].mix_count==11);
}

static void role_selection(void)
{
    for (int model=0;model<ROSTER_COUNT;++model) {
        Match m={.lineup={model,(model+1)%ROSTER_COUNT},.clinch={.owner=-1}};
        Wrestler *a=&m.wrestler[0];
        const Rig *r=&rigs[model];
        assert(motion_match(&m,0).track.offset==r->solo[CLIP_GUARD].offset);
        a->walk=1; a->step=.25f;
        assert(motion_match(&m,0).track.offset==r->solo[CLIP_WALK].offset);
        for (int i=PUNCH;i<=GRAB;++i) {
            a->move=i;
            a->age=moves[i].timing.contact;
            Motion motion=motion_match(&m,0);
            assert(motion.track.offset==r->solo[i==PUNCH?CLIP_JAB:CLIP_GRAB].offset);
            assert(motion.frame>0 && motion.frame<motion.track.count);
        }
        m.clinch.owner=0;
        for (int move=GRAB+1;move<MOVE_COUNT;++move) {
            a->move=move;
            a->age=moves[move].timing.contact;
            Motion lead=motion_match(&m,0),receive=motion_match(&m,1);
            assert(lead.frame==receive.frame && lead.frame<lead.track.count);
            assert(lead.track.offset==r->pair[moves[move].pair][LEAD].offset);
            assert(receive.track.offset==rigs[m.lineup[1]].pair[moves[move].pair][RECEIVE].offset);
        }
    }
}

static void transitions(void)
{
    const Rig *r=&rigs[BLAZE_MODEL];
    MotionPlayer player={0};
    Motion a={.track=r->solo[CLIP_GUARD],.frame=3,.fade=6};
    Motion b={.track=r->solo[CLIP_WALK],.frame=6,.fade=6,.heading=3.14159f};
    read_keys(a,&player,0);
    Pose initial=player.current;
    read_keys(b,&player,15);
    assert(distance(player.current.pelvis,initial.pelvis)<.00001f);
    read_keys(b,&player,18);
    SceneTransform middle[PALETTE];
    motion_skin(r,&player.current,middle);
    assert(fabsf(middle[0].x.x)<.05f);
    read_keys(b,&player,21);
    motion_skin(r,&player.current,middle);
    assert(middle[0].x.x<-.99f);
}

int main(void)
{
    bank=fopen("assets/roster.bin","rb");
    assert(bank && !fseek(bank,0,SEEK_END));
    bank_size=ftell(bank);
    library();
    role_selection();
    transitions();
    fclose(bank);
    printf("Passed: %u clips, %u keys, bone transforms, skin weights and paired recoveries.\n",clips,frames);
    return 0;
}
