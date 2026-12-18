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

static void joints(const Rig *r, Clip clip, float frame, V3 out[JOINTS])
{
    Pose pose=sample(clip,frame,v3(0,0,0),0);
    SceneTransform mat[PALETTE];
    motion_skin(r,&pose,mat);
    for (int i=0;i<JOINTS;++i) out[i]=pivot(mat[i],r->bind[i]);
}

static void grip_tracks(int lead,int other,bool rear)
{
    const int change=STRONG_TICKS-moves[GRAB].timing.contact;
    const HoldId quick=rear ? HOLD_RearControl : HOLD_CollarTie;
    const HoldId strong=rear ? HOLD_WaistLock : HOLD_BodyLock;
    // Exercise both controller orders, including two copies of the same model.
    for (int owner=0;owner<2;++owner) {
        Match m={.clinch={.owner=owner,.rear=rear,.corner=owner==1,.elapsed=change}};
        m.lineup[owner]=lead;
        m.lineup[1-owner]=other;
        for (int i=0;i<2;++i) {
            const Rig *r=&rigs[m.lineup[i]];
            const Clip (*c)[2]=r->clinch[m.lineup[1-i]];
            int role=i==owner?LEAD:RECEIVE;
            m.clinch.strong=false;
            m.clinch.elapsed=change;
            Motion a=motion_match(&m,i);
            assert(a.track.offset==c[quick][role].offset && a.frame>0);
            m.clinch.strong=true;
            Motion b=motion_match(&m,i);
            assert(b.track.offset==c[strong][role].offset && b.frame==0);
            assert(a.track.offset!=b.track.offset);
            V3 start[JOINTS],end[JOINTS];
            joints(r,a.track,a.frame,end);
            joints(r,b.track,0,start);
            for (int j=0;j<JOINTS;++j) assert(distance(start[j],end[j])<.001f);
            // Neither loop may ever replay the reach or the level change.
            for (int t=change+30;t<CLINCH_TICKS;++t) {
                m.clinch.elapsed=t;
                m.clinch.strong=false;
                assert(motion_match(&m,i).frame>=a.frame);
                m.clinch.strong=true;
                assert(motion_match(&m,i).frame>=10);
            }
        }
    }

    const Rig *a=&rigs[lead], *b=&rigs[other];
    for (int lock=0;lock<2;++lock) {
        HoldId id=lock?strong:quick;
        Clip ac=a->clinch[other][id][LEAD],bc=b->clinch[lead][id][RECEIVE];
        assert(ac.count==bc.count);
        V3 x[JOINTS],y[JOINTS],plant[2][JOINTS];
        joints(a,ac,ac.count-1,plant[0]);
        joints(b,bc,bc.count-1,plant[1]);
        const int elbow=rear?5:8;
        float lift=0,draw=0,brace=0;
        for (unsigned f=0;f<ac.count;++f) {
            joints(a,ac,f,x);
            joints(b,bc,f,y);
            // Leave clearance between elbows, particularly on the way into the body lock.
            assert(distance(x[5],y[elbow])>.14f);
            if (f<12) {
                lift=fmaxf(lift,x[6].y-plant[0][6].y);
                continue;
            }
            // Measure arm travel relative to the shoulder, excluding body translation.
            draw=fmaxf(draw,distance(vsub(x[6],x[4]),vsub(plant[0][6],plant[0][4])));
            brace=fmaxf(brace,distance(vsub(y[elbow],y[elbow-1]),
                                      vsub(plant[1][elbow],plant[1][elbow-1])));
            for (int j=12;j<=15;j+=3) {
                assert(distance(x[j],plant[0][j])<.001f);
                assert(distance(y[j],plant[1][j])<.001f);
            }
            if (lock) {
                assert(distance(x[16],x[17])<.09f);
                assert(x[1].y<a->bind[1].y-.19f);
            } else if (rear) {
                assert(distance(x[16],vmix(y[4],y[5],.76f))<.1f);
            } else {
                assert(distance(x[6],y[7])<.18f);
                assert(distance(x[9],vmix(y[4],y[5],.5f))<.18f);
                assert(x[16].y>x[17].y+.1f);
            }
        }
        if (!rear && !lock) assert(lift>.06f);
        assert(draw > (lock ? .03f : .05f));
        assert(brace > (lock ? .025f : .06f));
    }
}

static void suplex_tracks(int lead, int other)
{
    const Rig *a=&rigs[lead], *b=&rigs[other];
    Clip ac=a->strong_suplex[other][LEAD],bc=b->strong_suplex[lead][RECEIVE];
    const Move *move=&moves[CAT_VerticalSuplex];
    const bool use_b=lead==ATLAS_MODEL || lead==THUNDER_MODEL;
    assert(wrestler_move(lead,CTX_FRONT_STRONG,use_b?CMD_UP_B:CMD_UP_A)==CAT_VerticalSuplex);
    assert(ac.count==bc.count);
    for (int owner=0;owner<2;++owner) {
        Match m={.clinch={.owner=owner,.strong=true}};
        m.lineup[owner]=lead;
        m.lineup[1-owner]=other;
        m.wrestler[owner].move=CAT_VerticalSuplex;
        MoveTiming timing=motion_timing(&m.clinch,move);
        assert(ac.count==(unsigned)timing.duration+1);
        m.wrestler[owner].age=timing.contact;
        Motion x=motion_match(&m,owner),y=motion_match(&m,1-owner);
        assert(x.track.offset==ac.offset && y.track.offset==bc.offset);
        assert(x.frame==timing.contact && y.frame==x.frame);
        m.clinch.strong=false;
        m.wrestler[owner].age=move->timing.contact;
        x=motion_match(&m,owner);
        y=motion_match(&m,1-owner);
        assert(x.track.offset==a->pair[move->pair][LEAD].offset);
        assert(y.track.offset==b->pair[move->pair][RECEIVE].offset);
        assert(x.frame==45 && y.frame==45);
    }

    V3 x[JOINTS],y[JOINTS],lock[JOINTS];
    for (int role=0;role<2;++role) {
        const Rig *r=role==LEAD?a:b;
        const Clip clip=role==LEAD?ac:bc;
        const Clip grip=r->clinch[role==LEAD?other:lead][HOLD_BodyLock][role];
        const Clip base=r->pair[move->pair][role];
        joints(r,grip,18.4f,lock);
        joints(r,clip,0,x);
        for (int i=0;i<JOINTS;++i) assert(distance(x[i],lock[i])<.001f);
        joints(r,clip,clip.count-1,x);
        joints(r,base,base.count-1,y);
        for (int i=0;i<JOINTS;++i) assert(distance(x[i],y[i])<.001f);
    }
    // Check the three contacts through the lift, including mirror selections.
    for (int i=35;i<=89;++i) {
        joints(a,ac,i,x);
        joints(b,bc,i,y);
        assert(distance(x[6],y[1])<.27f);  // belt
        assert(distance(x[9],y[3])<.20f);  // head
        assert(distance(y[9],x[4])<.21f);  // draped arm
        if (i==36) assert(x[1].y<a->bind[1].y-.20f);
        if (i==78) assert(y[1].y>y[3].y && y[12].y>2.3f && y[15].y>2.3f);
    }
    joints(a,ac,127,x);
    joints(b,bc,127,y);
    assert(x[1].y<.21f && y[1].y<.21f);
}

static void library(void)
{
    for (int model=0;model<ROSTER_COUNT;++model) {
        const Rig *r=&rigs[model];
        assert(r->stride>0 && r->mix_count<=PALETTE-JOINTS);
        for (int i=0;i<SOLO_COUNT;++i)
            if (i!=CLIP_EXCHANGE || r->solo[i].count) check_clip(r,r->solo[i]);
        for (int i=CLIP_GRAB;i<=CLIP_REAR_GRAB;++i) {
            V3 open[JOINTS],reach[JOINTS];
            joints(r,r->solo[i],2,open);
            joints(r,r->solo[i],4,reach);
            assert(reach[6].z-reach[9].z > open[6].z-open[9].z+.12f);
            if (i==CLIP_GRAB) assert(reach[6].y>open[6].y+.15f);
        }
        for (int partner=0;partner<ROSTER_COUNT;++partner) {
            for (int hold=0;hold<HOLD_COUNT;++hold)
                for (int role=0;role<2;++role)
                    check_clip(r,r->clinch[partner][hold][role]);
            for (int role=0;role<2;++role)
                check_clip(r,r->strong_suplex[partner][role]);
            suplex_tracks(model,partner);
            grip_tracks(model,partner,false);
            grip_tracks(model,partner,true);
        }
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
        a->x=-.8f;
        assert(motion_match(&m,0).track.offset==r->solo[CLIP_REAR_GRAB].offset);
        m.clinch.owner=0;
        for (int move=GRAB+1;move<MOVE_COUNT;++move) {
            a->move=move;
            a->age=moves[move].timing.contact;
            Motion lead=motion_match(&m,0),receive=motion_match(&m,1);
            assert(lead.frame==receive.frame && lead.frame<lead.track.count);
            assert(lead.frame==moves[move].contact_frame);
            // Skip rendering the impact tick on a second pass.
            a->age--;
            Motion before=motion_match(&m,0);
            assert(before.frame<lead.frame && before.frame==motion_match(&m,1).frame);
            a->age+=2;
            Motion after=motion_match(&m,0);
            assert(after.frame>=lead.frame && after.frame==motion_match(&m,1).frame);
            if (lead.frame<lead.track.count-1) assert(after.frame>lead.frame);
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
    printf("Passed: %u clips, %u keys, front and rear grips, bone transforms, skin weights and paired recoveries.\n",clips,frames);
    return 0;
}
